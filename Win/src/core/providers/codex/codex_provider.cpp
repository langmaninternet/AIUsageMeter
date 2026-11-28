#include "providers/codex/codex_parse.h"
#include "providers/provider.h"
#include "util/file.h"

#include <algorithm>
#include <system_error>

namespace aum {

namespace {

namespace fs = std::filesystem;

constexpr int kMaxDayDirs = 9;    // > 7 ngày để luôn thấy event của window tuần
constexpr int kMaxFiles = 12;     // số file mới nhất (theo mtime) được xem xét
constexpr std::uintmax_t kTailBytes = 1u << 20;

struct SessionFile {
    fs::path path;
    fs::file_time_type mtime;
    std::uintmax_t size = 0;
};

// Liệt kê sessions/YYYY/MM/DD/*.jsonl của vài ngày gần nhất, mới nhất trước.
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
                dayDirs.push_back(d);
                if (static_cast<int>(dayDirs.size()) >= kMaxDayDirs) {
                    goto done;
                }
            }
        }
    }
done:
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

    ProviderStatus fetch(const FetchContext&) override {
        ProviderStatus st;
        st.id = ProviderId::Codex;
        st.fetchedAt = m_p.clock.now();
        auto home = codexHome();
        std::error_code ec;
        st.installed = fs::is_directory(home, ec);
        if (!st.installed) {
            st.lastError = Error{ErrorCode::NotInstalled, "~/.codex not found"};
            return st;
        }
        st.authenticated = fs::exists(home / "auth.json", ec); // chỉ kiểm tra tồn tại, không đọc token

        auto latest = findLatestEvent(home / "sessions");
        if (!latest) {
            st.lastError = Error{ErrorCode::NoData, "no rate_limits event in recent Codex sessions"};
            return st;
        }
        st.plan = codex::planDisplayName(latest->planType);
        st.dataAsOf = latest->timestamp;
        st.windows = codex::toWindows(*latest, st.fetchedAt);
        return st;
    }

private:
    Platform& m_p;
    // Cache: nếu file mới nhất không đổi thì không đọc lại.
    fs::path m_cacheKeyPath;
    fs::file_time_type m_cacheKeyTime{};
    std::uintmax_t m_cacheKeySize = 0;
    std::optional<codex::RateLimitEvent> m_cached;

    fs::path codexHome() const {
        auto env = m_p.env.getEnv("CODEX_HOME");
        if (!env.empty()) {
            return fs::path(std::u8string(env.begin(), env.end()));
        }
        return m_p.env.homeDir() / ".codex";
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
            // File cũ hơn event tốt nhất đã thấy thì không thể chứa event mới hơn.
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
