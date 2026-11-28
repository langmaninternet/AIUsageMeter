#include "providers/codex/codex_parse.h"
#include "providers/provider.h"
#include "usage/live_gate.h"
#include "util/file.h"

#include <algorithm>
#include <system_error>

namespace aum {

namespace {

namespace fs = std::filesystem;

constexpr const char* kUsageUrl = "https://chatgpt.com/backend-api/wham/usage";
constexpr auto kMinForcedInterval = std::chrono::seconds(60);
constexpr int kMaxDayDirs = 9; // > 7 days so the weekly window's event is always seen
constexpr int kMaxFiles = 12;  // newest files (by mtime) considered
constexpr std::uintmax_t kTailBytes = 1u << 20;

struct SessionFile {
    fs::path path;
    fs::file_time_type mtime;
    std::uintmax_t size = 0;
};

// sessions/YYYY/MM/DD/*.jsonl of the last few days, newest first.
std::vector<SessionFile> recentSessionFiles(const fs::path& sessions) {
    std::error_code ec;
    auto sortedDirs = [&](const fs::path& p) {
        std::vector<fs::path> dirs;
        for (auto it = fs::directory_iterator(p, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
            if (it->is_directory(ec)) {
                dirs.push_back(it->path());
            }
        }
        std::sort(dirs.begin(), dirs.end(), std::greater<>());
        return dirs;
    };
    std::vector<fs::path> dayDirs;
    for (const auto& y : sortedDirs(sessions)) {
        for (const auto& m : sortedDirs(y)) {
            for (const auto& d : sortedDirs(m)) {
                if (static_cast<int>(dayDirs.size()) < kMaxDayDirs) {
                    dayDirs.push_back(d);
                }
            }
        }
    }
    std::vector<SessionFile> files;
    for (const auto& d : dayDirs) {
        for (auto it = fs::directory_iterator(d, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
            if (it->is_regular_file(ec) && it->path().extension() == ".jsonl") {
                files.push_back({it->path(), it->last_write_time(ec), it->file_size(ec)});
            }
        }
    }
    std::sort(files.begin(), files.end(), [](const auto& a, const auto& b) { return a.mtime > b.mtime; });
    if (static_cast<int>(files.size()) > kMaxFiles) {
        files.resize(kMaxFiles);
    }
    return files;
}

class CodexProvider final : public IProvider {
public:
    explicit CodexProvider(Platform& p) : m_p(p) {}

    ProviderId id() const override { return ProviderId::Codex; }

    ProviderCapabilities capabilities() const override {
        return {.officialNumbers = true, .canPrime = true, .sessionWindowMinutes = 300};
    }

    ProcessQuery processQuery() const override {
        return {.exeNames = {"codex.exe", "codex"}, .pathExcludes = {}, .nodeCmdlineMarker = {"@openai/codex"}};
    }

    ProviderStatus fetch(const FetchContext& ctx) override {
        ProviderStatus st;
        st.id = ProviderId::Codex;
        st.fetchedAt = m_p.clock.now();
        auto home = codexHome(m_p.env);
        std::error_code ec;
        st.installed = fs::is_directory(home, ec);
        if (!st.installed) {
            st.lastError = Error{ErrorCode::NotInstalled, "Codex data folder not found"};
            return st;
        }
        st.authenticated = fs::exists(home / "auth.json", ec);

        std::optional<Error> liveError = askLive(ctx, st.fetchedAt);
        // Freshest numbers: the live answer or the newest session event (only written while Codex runs).
        std::optional<codex::RateLimitEvent> best = findLatestEvent(home / "sessions");
        if (m_live && (!best || m_live->timestamp >= best->timestamp)) {
            best = m_live;
        }
        if (!best) {
            st.lastError = liveError ? *liveError : Error{ErrorCode::NoData, "no Codex usage numbers yet"};
            return st;
        }
        st.plan = codex::planDisplayName(best->planType);
        st.dataAsOf = best->timestamp;
        st.windows = codex::toWindows(*best, st.fetchedAt);
        if (liveError && st.fetchedAt - best->timestamp > std::chrono::minutes(30)) {
            st.lastError = liveError;
        }
        return st;
    }

private:
    Platform& m_p;
    LiveGate m_gate;
    std::optional<SysSeconds> m_lastAttempt;
    std::optional<codex::RateLimitEvent> m_live;
    std::optional<Error> m_lastLiveError;
    // Cache: if the newest session file did not change, do not read it again.
    fs::path m_cacheKeyPath;
    fs::file_time_type m_cacheKeyTime{};
    std::uintmax_t m_cacheKeySize = 0;
    std::optional<codex::RateLimitEvent> m_cached;

    std::optional<Error> askLive(const FetchContext& ctx, SysSeconds now) {
        bool forced = ctx.forceLive && (!m_lastAttempt || now - *m_lastAttempt >= kMinForcedInterval);
        if (!ctx.allowNetwork || !(m_gate.due(now) || forced)) {
            return m_lastLiveError;
        }
        auto raw = m_p.credentials.read(CredentialId::CodexAuth);
        std::optional<codex::Auth> auth = raw ? codex::parseAuth(*raw, now) : std::nullopt;
        if (!auth) {
            // Not signed in with ChatGPT, API-key login, or expired token (Codex renews it itself).
            m_gate.done(now, 0);
            m_lastLiveError.reset();
            return std::nullopt;
        }
        m_lastAttempt = now;
        HttpRequest req;
        req.url = kUsageUrl;
        req.headers = {{"Authorization", "Bearer " + auth->accessToken},
                       {"ChatGPT-Account-Id", auth->accountId},
                       {"Accept", "application/json"}};
        auto resp = m_p.http.send(req);
        int status = resp ? resp->status : -1;
        std::optional<Error> err;
        if (!resp) {
            err = resp.error();
        } else if (status != 200) {
            err = Error{status == 401 || status == 403 ? ErrorCode::TokenExpired : ErrorCode::Http,
                        "usage endpoint HTTP " + std::to_string(status), status};
        } else if (auto ev = codex::parseLiveUsage(resp->body, now)) {
            m_live = std::move(ev);
        } else {
            err = Error{ErrorCode::Parse, "unreadable Codex usage answer"};
            status = -1;
        }
        m_gate.done(now, status);
        m_lastLiveError = err;
        return err;
    }

    std::optional<codex::RateLimitEvent> findLatestEvent(const fs::path& sessions) {
        auto files = recentSessionFiles(sessions);
        if (files.empty()) {
            return std::nullopt;
        }
        const auto& head = files.front();
        if (m_cached && head.path == m_cacheKeyPath && head.mtime == m_cacheKeyTime && head.size == m_cacheKeySize) {
            return m_cached;
        }
        std::optional<codex::RateLimitEvent> best;
        for (const auto& f : files) {
            // A file older than the best event found cannot contain a newer event.
            if (best) {
                auto fileTime = std::chrono::clock_cast<std::chrono::system_clock>(f.mtime);
                if (fileTime < best->timestamp) {
                    break;
                }
            }
            auto text = fileutil::readTail(f.path, kTailBytes);
            if (!text) {
                continue;
            }
            fileutil::forEachLine(*text, [&](std::string_view line) {
                if (auto ev = codex::parseJsonlLine(line); ev && (!best || ev->timestamp >= best->timestamp)) {
                    best = std::move(ev);
                }
                return true;
            });
        }
        m_cacheKeyPath = head.path;
        m_cacheKeyTime = head.mtime;
        m_cacheKeySize = head.size;
        m_cached = best;
        return best;
    }
};

} // namespace

std::unique_ptr<IProvider> makeCodexProvider(Platform& platform) {
    return std::make_unique<CodexProvider>(platform);
}

} // namespace aum
