#include "providers/claude/claude_parse.h"
#include "providers/provider.h"
#include "usage/live_gate.h"
#include "util/file.h"

#include <algorithm>
#include <fstream>
#include <map>
#include <system_error>

namespace aum {

namespace {

namespace fs = std::filesystem;

constexpr const char* kUsageUrl = "https://api.anthropic.com/api/oauth/usage";
constexpr auto kMinForcedInterval = std::chrono::seconds(60); // a manual Refresh never asks more than once a minute
constexpr auto kLocalLookback = std::chrono::hours(10);
constexpr int kSessionMinutes = 300;

// Incremental reader for Claude Code's JSONL files: remembers each file's offset and only reads what was appended.
class JsonlTracker {
public:
    std::vector<claude::AssistantEvent> collect(const fs::path& projectsDir, SysSeconds now) {
        std::error_code ec;
        const auto cutoff = now - kLocalLookback;
        const auto fileCutoff = std::chrono::file_clock::now() - kLocalLookback;
        if (!fs::is_directory(projectsDir, ec)) {
            return {};
        }
        std::map<fs::path, bool> alive;
        for (auto it = fs::recursive_directory_iterator(projectsDir, fs::directory_options::skip_permission_denied, ec);
             !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
            if (it.depth() > 3) {
                it.disable_recursion_pending();
                continue;
            }
            const auto& entry = *it;
            if (!entry.is_regular_file(ec) || entry.path().extension() != ".jsonl") {
                continue;
            }
            auto mtime = entry.last_write_time(ec);
            if (ec || mtime < fileCutoff) {
                continue;
            }
            alive[entry.path()] = true;
            readNew(entry.path(), entry.file_size(ec));
        }
        // Drop files outside the time range and events that are too old.
        std::vector<claude::AssistantEvent> out;
        for (auto it = m_files.begin(); it != m_files.end();) {
            if (!alive.contains(it->first)) {
                it = m_files.erase(it);
                continue;
            }
            auto& evs = it->second.events;
            std::erase_if(evs, [&](const claude::AssistantEvent& e) { return e.timestamp < cutoff; });
            out.insert(out.end(), evs.begin(), evs.end());
            ++it;
        }
        return out;
    }

private:
    struct FileState {
        std::uintmax_t offset = 0;
        std::vector<claude::AssistantEvent> events;
    };
    std::map<fs::path, FileState> m_files;

    void readNew(const fs::path& path, std::uintmax_t size) {
        auto& st = m_files[path];
        if (size < st.offset) { // file was rewritten
            st = {};
        }
        if (size == st.offset) {
            return;
        }
        // First time we see a large file: only its tail matters (older events are outside the lookback).
        if (st.offset == 0 && size > (8u << 20)) {
            if (auto tail = fileutil::readTail(path, 8u << 20)) {
                consume(st, *tail);
            }
            st.offset = size;
            return;
        }
        constexpr std::uintmax_t kMaxChunk = 64u << 20;
        std::uintmax_t want = std::min(size - st.offset, kMaxChunk);
        std::ifstream in(path, std::ios::binary);
        if (!in) {
            return;
        }
        in.seekg(static_cast<std::streamoff>(st.offset));
        std::string buf(static_cast<std::size_t>(want), '\0');
        in.read(buf.data(), static_cast<std::streamsize>(want));
        buf.resize(static_cast<std::size_t>(in.gcount()));
        // Only up to the last complete line; the partial line is read next time.
        auto lastNl = buf.rfind('\n');
        if (lastNl == std::string::npos) {
            return;
        }
        buf.resize(lastNl + 1);
        consume(st, buf);
        st.offset += buf.size();
    }

    static void consume(FileState& st, std::string_view text) {
        fileutil::forEachLine(text, [&](std::string_view line) {
            if (auto e = claude::parseJsonlLine(line)) {
                st.events.push_back(std::move(*e));
            }
            return true;
        });
    }
};

class ClaudeProvider final : public IProvider {
public:
    explicit ClaudeProvider(Platform& p) : m_p(p) {}

    ProviderId id() const override { return ProviderId::Claude; }

    ProviderCapabilities capabilities() const override {
        return {.officialNumbers = true, .canPrime = true, .sessionWindowMinutes = kSessionMinutes};
    }

    ProcessQuery processQuery() const override {
        // claude.exe of Claude Desktop (AnthropicClaude folder) is not Claude Code.
        return {.exeNames = {"claude.exe", "claude"},
                .pathExcludes = {"AnthropicClaude"},
                .nodeCmdlineMarker = {"@anthropic-ai/claude-code"}};
    }

    ProviderStatus fetch(const FetchContext& ctx) override {
        ProviderStatus st;
        st.id = ProviderId::Claude;
        st.fetchedAt = m_p.clock.now();
        const auto now = st.fetchedAt;
        const auto dir = claudeDir(m_p.env);
        std::error_code ec;
        st.installed = fs::is_directory(dir, ec);
        if (!st.installed) {
            st.lastError = Error{ErrorCode::NotInstalled, "Claude Code data folder not found"};
            return st;
        }

        readConfig();
        std::optional<Error> liveError = askLive(ctx, st);
        if (!m_config.plan.empty()) {
            st.plan = m_config.plan; // oauthAccount is more precise ("Team Standard") than subscriptionType
        }

        // Freshest official numbers: the live answer or the cache Claude Code wrote to ~/.claude.json.
        const std::vector<UsageWindow>* windows = nullptr;
        std::optional<SysSeconds> asOf;
        if (m_live) {
            windows = &m_live->windows;
            asOf = m_live->at;
        }
        if (!m_config.cachedWindows.empty() && m_config.cachedAt && (!asOf || *m_config.cachedAt > *asOf)) {
            windows = &m_config.cachedWindows;
            asOf = m_config.cachedAt;
        }
        if (windows) {
            st.windows = *windows;
            expireWindows(st.windows, now);
            st.dataAsOf = asOf;
            // Surface the problem only when the numbers start getting old.
            if (liveError && now - *asOf > std::chrono::minutes(30)) {
                st.lastError = liveError;
            }
            return st;
        }
        st.lastError = liveError ? *liveError : Error{ErrorCode::NoData, "no usage numbers yet"};
        st.windows = localEstimate(dir / "projects", now);
        return st;
    }

private:
    struct Live {
        std::vector<UsageWindow> windows;
        SysSeconds at;
    };

    Platform& m_p;
    JsonlTracker m_jsonl;
    LiveGate m_gate;
    std::optional<SysSeconds> m_lastAttempt;
    std::optional<Live> m_live;
    std::optional<Error> m_lastLiveError;
    claude::ClaudeConfig m_config;
    fs::file_time_type m_configTime{};

    // ~/.claude.json can be a few MB: parse it again only when it changed.
    void readConfig() {
        std::error_code ec;
        auto file = claudeConfigFile(m_p.env);
        auto mtime = fs::last_write_time(file, ec);
        if (ec || mtime == m_configTime) {
            return;
        }
        if (auto text = fileutil::readFile(file, 32u << 20)) {
            if (auto cfg = claude::parseClaudeConfig(*text)) {
                m_config = std::move(*cfg);
                m_configTime = mtime;
            }
        }
    }

    // Asks the usage endpoint when due. Returns the current problem with live numbers, if any.
    std::optional<Error> askLive(const FetchContext& ctx, ProviderStatus& st) {
        const auto now = st.fetchedAt;
        auto raw = m_p.credentials.read(CredentialId::ClaudeOauth);
        if (!raw) {
            return Error{ErrorCode::NotAuthenticated, "no Claude Code credential"};
        }
        auto cred = claude::parseCredentials(*raw);
        if (!cred) {
            return cred.error();
        }
        st.authenticated = true;
        st.plan = claude::planDisplayName(cred->subscriptionType, cred->rateLimitTier);
        if (!claude::tokenUsable(*cred, now)) {
            // Never renew the token ourselves (that would overwrite the CLI's credentials).
            m_gate.done(now, 0);
            return Error{ErrorCode::TokenExpired, "sign-in expired, open Claude Code to renew it"};
        }
        bool forced = ctx.forceLive && (!m_lastAttempt || now - *m_lastAttempt >= kMinForcedInterval);
        if (!ctx.allowNetwork || !(m_gate.due(now) || forced)) {
            return m_lastLiveError;
        }
        m_lastAttempt = now;
        HttpRequest req;
        req.url = kUsageUrl;
        req.headers = {{"Authorization", "Bearer " + cred->accessToken},
                       {"anthropic-beta", "oauth-2025-04-20"},
                       {"Accept", "application/json"}};
        auto resp = m_p.http.send(req);
        int status = resp ? resp->status : -1;
        std::optional<Error> err;
        if (!resp) {
            err = resp.error();
        } else if (status == 401 || status == 403) {
            err = Error{ErrorCode::TokenExpired, "usage endpoint rejected the token, open Claude Code to renew it",
                        status};
        } else if (status != 200) {
            err = Error{ErrorCode::Http, "usage endpoint HTTP " + std::to_string(status), status};
        } else if (auto windows = claude::parseUsageResponse(resp->body)) {
            m_live = Live{std::move(*windows), now};
        } else {
            err = windows.error();
            status = -1; // an answer we cannot read: back off like a failure
        }
        m_gate.done(now, status);
        m_lastLiveError = err;
        return err;
    }

    std::vector<UsageWindow> localEstimate(const fs::path& projectsDir, SysSeconds now) {
        auto est = claude::estimateSessionWindow(m_jsonl.collect(projectsDir, now), now, kSessionMinutes);
        UsageWindow w;
        w.kind = WindowKind::Session5h;
        w.label = "5h";
        w.windowMinutes = kSessionMinutes;
        w.confidence = Confidence::Estimated;
        if (est.windowEnd) {
            w.startedAt = est.windowStart;
            w.resetsAt = est.windowEnd;
            w.tokens = est.tokens;
        } else {
            w.usedPercent = 0.0; // no activity on this computer in the last 5 hours
        }
        return {w};
    }
};

} // namespace

std::unique_ptr<IProvider> makeClaudeProvider(Platform& platform) {
    return std::make_unique<ClaudeProvider>(platform);
}

} // namespace aum
