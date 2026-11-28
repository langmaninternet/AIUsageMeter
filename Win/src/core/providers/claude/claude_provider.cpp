#include "providers/claude/claude_parse.h"
#include "providers/provider.h"
#include "util/file.h"

#include <algorithm>
#include <fstream>
#include <map>
#include <system_error>

namespace aum {

namespace {

namespace fs = std::filesystem;

constexpr const char* kUsageUrl = "https://api.anthropic.com/api/oauth/usage";
constexpr auto kMinNetworkInterval = std::chrono::seconds(60); // docs: tối đa 1 lần/phút
constexpr auto kLocalLookback = std::chrono::hours(10);
constexpr int kSessionMinutes = 300;

// Đọc tăng dần các file JSONL của Claude Code: nhớ offset từng file, chỉ đọc phần mới.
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
        // Bỏ file không còn nằm trong khoảng thời gian quan tâm, và event quá cũ.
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
        if (size < st.offset) { // file bị ghi lại từ đầu
            st = {};
        }
        if (size == st.offset) {
            return;
        }
        constexpr std::uintmax_t kMaxChunk = 64u << 20;
        std::uintmax_t want = std::min(size - st.offset, kMaxChunk);
        // Lần đầu gặp file lớn: chỉ đọc phần cuối (event cũ hơn lookback không cần).
        if (st.offset == 0 && size > (8u << 20)) {
            auto tail = fileutil::readTail(path, 8u << 20);
            if (tail) {
                consume(st, *tail);
            }
            st.offset = size;
            return;
        }
        std::ifstream in(path, std::ios::binary);
        if (!in) {
            return;
        }
        in.seekg(static_cast<std::streamoff>(st.offset));
        std::string buf(static_cast<std::size_t>(want), '\0');
        in.read(buf.data(), static_cast<std::streamsize>(want));
        buf.resize(static_cast<std::size_t>(in.gcount()));
        // Chỉ xử lý tới dòng hoàn chỉnh cuối cùng; phần dở dang để lần sau.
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
        // claude.exe của Claude Desktop (thư mục AnthropicClaude) không phải Claude Code.
        return {.exeNames = {"claude.exe", "claude"},
                .pathExcludes = {"AnthropicClaude"},
                .nodeCmdlineMarker = {"@anthropic-ai/claude-code"}};
    }

    ProviderStatus fetch(const FetchContext& ctx) override {
        ProviderStatus st;
        st.id = ProviderId::Claude;
        st.fetchedAt = m_p.clock.now();
        const auto home = m_p.env.homeDir() / ".claude";
        std::error_code ec;
        st.installed = fs::is_directory(home, ec);
        if (!st.installed) {
            st.lastError = Error{ErrorCode::NotInstalled, "~/.claude not found"};
            return st;
        }

        auto official = fetchOfficial(ctx, st);
        if (official) {
            st.windows = std::move(*official);
            st.dataAsOf = m_lastOfficialAt;
        } else {
            st.lastError = official.error();
            st.windows = localEstimate(home / "projects", st.fetchedAt);
        }
        return st;
    }

private:
    Platform& m_p;
    JsonlTracker m_jsonl;
    std::optional<std::vector<UsageWindow>> m_cachedOfficial;
    std::optional<SysSeconds> m_lastOfficialAt;
    std::optional<SysSeconds> m_lastAttemptAt;

    Result<std::vector<UsageWindow>> fetchOfficial(const FetchContext& ctx, ProviderStatus& st) {
        auto raw = m_p.credentials.read(CredentialId::ClaudeOauth);
        if (!raw) {
            return fail(ErrorCode::NotAuthenticated, "no Claude Code credential (sign in to Claude Code)");
        }
        auto cred = claude::parseCredentials(*raw);
        if (!cred) {
            return std::unexpected(cred.error());
        }
        st.authenticated = true;
        st.plan = claude::planDisplayName(cred->subscriptionType, cred->rateLimitTier);
        const auto now = st.fetchedAt;
        if (cred->expiresAt && *cred->expiresAt <= now) {
            // Không tự refresh để tránh ghi đè credential của CLI (docs/03-providers.md).
            return fail(ErrorCode::TokenExpired, "token expired, open Claude Code to refresh sign-in");
        }
        // Giới hạn tần suất gọi mạng.
        if (m_lastAttemptAt && now - *m_lastAttemptAt < kMinNetworkInterval && m_cachedOfficial) {
            return *m_cachedOfficial;
        }
        if (!ctx.allowNetwork) {
            if (m_cachedOfficial) {
                return *m_cachedOfficial;
            }
            return fail(ErrorCode::Network, "network disabled");
        }
        m_lastAttemptAt = now;
        HttpRequest req;
        req.url = kUsageUrl;
        req.headers = {{"Authorization", "Bearer " + cred->accessToken},
                       {"anthropic-beta", "oauth-2025-04-20"},
                       {"Accept", "application/json"}};
        auto resp = m_p.http.send(req);
        if (!resp) {
            return std::unexpected(resp.error());
        }
        if (resp->status == 401 || resp->status == 403) {
            return fail(ErrorCode::TokenExpired, "usage endpoint rejected token, open Claude Code to refresh sign-in",
                        resp->status);
        }
        if (resp->status != 200) {
            if (m_cachedOfficial && resp->status == 429) {
                return *m_cachedOfficial;
            }
            return fail(ErrorCode::Http, "usage endpoint HTTP " + std::to_string(resp->status), resp->status);
        }
        auto windows = claude::parseUsageResponse(resp->body);
        if (!windows) {
            return windows;
        }
        m_cachedOfficial = *windows;
        m_lastOfficialAt = now;
        return windows;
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
            w.usedPercent = 0.0; // không có hoạt động trong 5h qua trên máy này
        }
        return {w};
    }
};

} // namespace

std::unique_ptr<IProvider> makeClaudeProvider(Platform& platform) {
    return std::make_unique<ClaudeProvider>(platform);
}

} // namespace aum
