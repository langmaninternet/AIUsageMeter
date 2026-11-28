#include "test.h"

#include "usage/usage_service.h"
#include "util/time.h"

#include <filesystem>
#include <map>
#include <random>

using namespace aum;
namespace fs = std::filesystem;

namespace {

constexpr const char* kClaudeUrl = "https://api.anthropic.com/api/oauth/usage";
constexpr const char* kCodexUrl = "https://chatgpt.com/backend-api/wham/usage";

struct FakeHttp : IHttpClient {
    std::map<std::string, HttpResponse> responses;
    std::map<std::string, int> calls;
    std::map<std::string, HttpRequest> last;
    Result<HttpResponse> send(const HttpRequest& r) override {
        ++calls[r.url];
        last[r.url] = r;
        auto it = responses.find(r.url);
        if (it == responses.end()) {
            return fail(ErrorCode::Network, "no route");
        }
        return it->second;
    }
};

struct FakeCreds : ICredentialStore {
    std::optional<std::string> claude;
    std::optional<std::string> codex;
    Result<std::string> read(CredentialId id) override {
        const auto& v = id == CredentialId::ClaudeOauth ? claude : codex;
        if (!v) {
            return fail(ErrorCode::NotAuthenticated, "none");
        }
        return *v;
    }
};

struct FakeProcs : IProcessScanner {
    std::vector<int> counts;
    std::vector<int> count(std::span<const ProcessQuery> q) override {
        auto out = counts;
        out.resize(q.size());
        return out;
    }
};

struct FakeEnv : IEnvironment {
    fs::path home;
    fs::path homeDir() const override { return home; }
    fs::path configDir() const override { return home / "cfg"; }
    fs::path dataDir() const override { return home / "data"; }
    std::string getEnv(const char*) const override { return {}; }
};

struct FakeClock : IClock {
    SysSeconds t;
    SysSeconds now() const override { return t; }
};

// Fake home: ~/.claude/projects/p/s.jsonl and ~/.codex/sessions/2026/11/28/rollout.jsonl.
struct TempHome {
    fs::path root;
    TempHome() {
        std::random_device rd;
        root = fs::temp_directory_path() / ("aum-test-" + std::to_string(rd()));
        fs::create_directories(root / ".claude/projects/p");
        fs::create_directories(root / ".codex/sessions/2026/11/28");
        fs::copy_file(aumtest::fixturePath("claude/session.jsonl"), root / ".claude/projects/p/s.jsonl");
        fs::copy_file(aumtest::fixturePath("codex/rollout.jsonl"), root / ".codex/sessions/2026/11/28/rollout.jsonl");
        // CopyFile keeps the source mtime; reset it so the files are inside the providers' lookback.
        auto now = fs::file_time_type::clock::now();
        fs::last_write_time(root / ".claude/projects/p/s.jsonl", now);
        fs::last_write_time(root / ".codex/sessions/2026/11/28/rollout.jsonl", now);
    }
    ~TempHome() {
        std::error_code ec;
        fs::remove_all(root, ec);
    }
    void addClaudeJson() { fs::copy_file(aumtest::fixturePath("claude/claude.json"), root / ".claude.json"); }
};

struct Rig {
    TempHome home;
    FakeHttp http;
    FakeCreds creds;
    FakeProcs procs;
    FakeEnv env;
    FakeClock clock;
    Platform platform{http, creds, procs, env, clock};

    Rig() {
        env.home = home.root;
        clock.t = *timeutil::parseIso8601("2026-11-28T05:00:00Z"); // inside the fixture's window
        creds.claude = aumtest::readFixture("claude/credentials.json");
        http.responses[kClaudeUrl] = {200, aumtest::readFixture("claude/usage_response.json")};
    }

    UsageService make() {
        std::vector<std::unique_ptr<IProvider>> p;
        p.push_back(makeClaudeProvider(platform));
        p.push_back(makeCodexProvider(platform));
        return UsageService(platform, std::move(p));
    }

    bool header(const char* url, const char* name, const char* prefix) {
        for (const auto& [k, v] : http.last[url].headers) {
            if (k == name && v.starts_with(prefix)) {
                return true;
            }
        }
        return false;
    }
};

} // namespace

TEST_CASE("usage: claude official numbers via endpoint") {
    Rig rig;
    rig.procs.counts = {2, 0};
    auto svc = rig.make();
    auto snap = svc.refresh();
    REQUIRE(snap.providers.size() == 2);
    const auto& c = snap.providers[0];
    CHECK(c.id == ProviderId::Claude);
    CHECK(c.installed);
    CHECK(c.authenticated);
    CHECK(c.runningProcesses == 2);
    CHECK(c.plan == "Max 5x");
    CHECK(!c.lastError.has_value());
    REQUIRE(c.windows.size() == 3);
    CHECK(c.windows[0].confidence == Confidence::Official);
    CHECK(rig.http.calls[kClaudeUrl] == 1);
    CHECK(rig.header(kClaudeUrl, "anthropic-beta", "oauth-2025-04-20"));
    CHECK(rig.header(kClaudeUrl, "Authorization", "Bearer "));
}

TEST_CASE("usage: claude endpoint asked every 5 minutes, manual refresh at most once a minute") {
    Rig rig;
    auto svc = rig.make();
    svc.refresh();
    rig.clock.t += std::chrono::seconds(90);
    auto snap = svc.refresh();
    CHECK(rig.http.calls[kClaudeUrl] == 1);
    CHECK(snap.providers[0].windows[0].usedPercent == 50.0);
    FetchContext force;
    force.forceLive = true;
    svc.refresh(force); // 90 s after the last request: allowed
    CHECK(rig.http.calls[kClaudeUrl] == 2);
    rig.clock.t += std::chrono::seconds(20);
    svc.refresh(force); // 20 s: refused
    CHECK(rig.http.calls[kClaudeUrl] == 2);
    rig.clock.t += std::chrono::minutes(5);
    svc.refresh();
    CHECK(rig.http.calls[kClaudeUrl] == 3);
}

TEST_CASE("usage: claude backs off after failures") {
    Rig rig;
    rig.http.responses[kClaudeUrl] = {500, ""};
    auto svc = rig.make();
    svc.refresh();
    rig.clock.t += std::chrono::minutes(5);
    svc.refresh(); // 2nd attempt
    rig.clock.t += std::chrono::minutes(5);
    svc.refresh(); // backing off (10 min after the 2nd failure)
    CHECK(rig.http.calls[kClaudeUrl] == 2);
}

TEST_CASE("usage: claude falls back to local estimate on 401") {
    Rig rig;
    rig.http.responses[kClaudeUrl] = {401, "{\"error\":\"unauthorized\"}"};
    auto svc = rig.make();
    auto c = svc.refresh().providers[0];
    REQUIRE(c.lastError.has_value());
    CHECK(c.lastError->code == ErrorCode::TokenExpired);
    REQUIRE(c.windows.size() == 1);
    CHECK(c.windows[0].confidence == Confidence::Estimated);
    CHECK(c.windows[0].tokens == 1140);
    CHECK(timeutil::formatIso8601(*c.windows[0].resetsAt) == "2026-11-28T08:00:10Z");
}

TEST_CASE("usage: claude uses ~/.claude.json cache when the endpoint fails") {
    Rig rig;
    rig.home.addClaudeJson();
    rig.http.responses[kClaudeUrl] = {500, ""};
    auto svc = rig.make();
    auto c = svc.refresh().providers[0];
    CHECK(c.plan == "Team Standard");
    REQUIRE(c.windows.size() == 2);
    CHECK(c.windows[0].usedPercent == 40.0);
    CHECK(c.windows[0].confidence == Confidence::Official);
    CHECK(timeutil::formatIso8601(*c.dataAsOf) == "2026-11-28T05:00:00Z");
    CHECK(!c.lastError.has_value()); // cache is fresh: no warning yet
    rig.clock.t += std::chrono::minutes(45);
    c = svc.refresh().providers[0];
    REQUIRE(c.lastError.has_value()); // cache getting old: surface the endpoint problem
    CHECK(c.lastError->code == ErrorCode::Http);
}

TEST_CASE("usage: claude prefers the newer of live answer and cache") {
    Rig rig;
    rig.home.addClaudeJson(); // cache at 05:00
    rig.clock.t = *timeutil::parseIso8601("2026-11-28T05:10:00Z");
    auto svc = rig.make();
    auto c = svc.refresh().providers[0];
    CHECK(c.windows[0].usedPercent == 50.0); // live answer (05:10) beats cache (05:00)
}

TEST_CASE("usage: claude expired token does not call network") {
    Rig rig;
    rig.clock.t = *timeutil::parseIso8601("2026-11-28T11:00:00Z"); // fixture expiresAt = 10:00Z
    auto svc = rig.make();
    auto c = svc.refresh().providers[0];
    CHECK(rig.http.calls[kClaudeUrl] == 0);
    REQUIRE(c.lastError.has_value());
    CHECK(c.lastError->code == ErrorCode::TokenExpired);
}

TEST_CASE("usage: claude without credential") {
    Rig rig;
    rig.creds.claude.reset();
    auto svc = rig.make();
    auto c = svc.refresh().providers[0];
    CHECK(!c.authenticated);
    REQUIRE(c.lastError.has_value());
    CHECK(c.lastError->code == ErrorCode::NotAuthenticated);
    CHECK(rig.http.calls[kClaudeUrl] == 0);
}

TEST_CASE("usage: codex reads latest session event without a ChatGPT login") {
    Rig rig;
    auto svc = rig.make();
    auto x = svc.refresh().providers[1];
    CHECK(x.id == ProviderId::Codex);
    CHECK(x.installed);
    CHECK(x.plan == "Plus");
    CHECK(rig.http.calls[kCodexUrl] == 0);
    REQUIRE(x.windows.size() == 2);
    CHECK(x.windows[0].usedPercent == 88.0);
    CHECK(x.windows[1].usedPercent == 75.0);
    REQUIRE(x.dataAsOf.has_value());
    CHECK(timeutil::formatIso8601(*x.dataAsOf) == "2026-11-28T03:54:13Z");
}

TEST_CASE("usage: codex live endpoint is newer than the session log") {
    Rig rig;
    rig.creds.codex = aumtest::readFixture("codex/auth.json");
    rig.http.responses[kCodexUrl] = {200, aumtest::readFixture("codex/live_usage.json")};
    auto svc = rig.make();
    auto x = svc.refresh().providers[1];
    CHECK(rig.http.calls[kCodexUrl] == 1);
    CHECK(rig.header(kCodexUrl, "ChatGPT-Account-Id", "00000000-fake-account"));
    CHECK(rig.header(kCodexUrl, "Authorization", "Bearer "));
    REQUIRE(x.windows.size() == 2);
    CHECK(x.windows[0].usedPercent == 100.0);
    CHECK(x.windows[1].usedPercent == 77.0);
    CHECK(x.dataAsOf == rig.clock.t);
}

TEST_CASE("usage: codex live failure keeps session numbers") {
    Rig rig;
    rig.creds.codex = aumtest::readFixture("codex/auth.json");
    rig.http.responses[kCodexUrl] = {429, ""};
    auto svc = rig.make();
    auto x = svc.refresh().providers[1];
    REQUIRE(x.windows.size() == 2);
    CHECK(x.windows[0].usedPercent == 88.0);
    REQUIRE(x.lastError.has_value()); // session data is > 30 min old
    CHECK(x.lastError->httpStatus == 429);
}

TEST_CASE("usage: providers not installed") {
    Rig rig;
    rig.env.home = rig.home.root / "empty";
    auto svc = rig.make();
    auto snap = svc.refresh();
    for (const auto& p : snap.providers) {
        CHECK(!p.installed);
        REQUIRE(p.lastError.has_value());
        CHECK(p.lastError->code == ErrorCode::NotInstalled);
    }
}
