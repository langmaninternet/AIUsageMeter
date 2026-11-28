#include "test.h"

#include "usage/usage_service.h"
#include "util/time.h"

#include <filesystem>
#include <fstream>
#include <random>

using namespace aum;
namespace fs = std::filesystem;

namespace {

struct FakeHttp : IHttpClient {
    int calls = 0;
    HttpRequest last;
    HttpResponse response{200, ""};
    Result<HttpResponse> send(const HttpRequest& r) override {
        ++calls;
        last = r;
        return response;
    }
};

struct FakeCreds : ICredentialStore {
    std::optional<std::string> content;
    Result<std::string> read(CredentialId) override {
        if (!content) {
            return fail(ErrorCode::NotAuthenticated, "none");
        }
        return *content;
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

// Thư mục home giả: ~/.claude/projects/p/s.jsonl và ~/.codex/sessions/2026/11/28/rollout.jsonl.
struct TempHome {
    fs::path root;
    TempHome() {
        std::random_device rd;
        root = fs::temp_directory_path() / ("aum-test-" + std::to_string(rd()));
        fs::create_directories(root / ".claude/projects/p");
        fs::create_directories(root / ".codex/sessions/2026/11/28");
        fs::copy_file(aumtest::fixturePath("claude/session.jsonl"), root / ".claude/projects/p/s.jsonl");
        fs::copy_file(aumtest::fixturePath("codex/rollout.jsonl"), root / ".codex/sessions/2026/11/28/rollout.jsonl");
        // CopyFile giữ mtime của file nguồn; đặt lại để file nằm trong khoảng lookback của provider.
        auto now = fs::file_time_type::clock::now();
        fs::last_write_time(root / ".claude/projects/p/s.jsonl", now);
        fs::last_write_time(root / ".codex/sessions/2026/11/28/rollout.jsonl", now);
    }
    ~TempHome() {
        std::error_code ec;
        fs::remove_all(root, ec);
    }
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
        // Ngay trong window của fixture; file JSONL vừa copy có mtime "bây giờ" nên vẫn nằm trong lookback.
        clock.t = *timeutil::parseIso8601("2026-11-28T05:00:00Z");
        creds.content = aumtest::readFixture("claude/credentials.json");
        http.response = {200, aumtest::readFixture("claude/usage_response.json")};
    }

    UsageService make() {
        std::vector<std::unique_ptr<IProvider>> p;
        p.push_back(makeClaudeProvider(platform));
        p.push_back(makeCodexProvider(platform));
        return UsageService(platform, std::move(p));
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
    CHECK(rig.http.calls == 1);
    CHECK(rig.http.last.url == "https://api.anthropic.com/api/oauth/usage");
    bool hasBeta = false, hasAuth = false;
    for (const auto& [k, v] : rig.http.last.headers) {
        hasBeta |= k == "anthropic-beta" && v == "oauth-2025-04-20";
        hasAuth |= k == "Authorization" && v.starts_with("Bearer ");
    }
    CHECK(hasBeta);
    CHECK(hasAuth);
}

TEST_CASE("usage: claude endpoint rate limited to once per minute") {
    Rig rig;
    auto svc = rig.make();
    svc.refresh();
    rig.clock.t += std::chrono::seconds(30);
    auto snap = svc.refresh();
    CHECK(rig.http.calls == 1);
    CHECK(snap.providers[0].windows[0].usedPercent == 50.0);
    rig.clock.t += std::chrono::seconds(40);
    svc.refresh();
    CHECK(rig.http.calls == 2);
}

TEST_CASE("usage: claude falls back to local estimate on 401") {
    Rig rig;
    rig.http.response = {401, "{\"error\":\"unauthorized\"}"};
    auto svc = rig.make();
    auto c = svc.refresh().providers[0];
    REQUIRE(c.lastError.has_value());
    CHECK(c.lastError->code == ErrorCode::TokenExpired);
    REQUIRE(c.windows.size() == 1);
    CHECK(c.windows[0].confidence == Confidence::Estimated);
    CHECK(c.windows[0].tokens == 1140);
    CHECK(timeutil::formatIso8601(*c.windows[0].resetsAt) == "2026-11-28T08:00:10Z");
}

TEST_CASE("usage: claude expired token does not call network") {
    Rig rig;
    rig.clock.t = *timeutil::parseIso8601("2026-11-28T11:00:00Z"); // expiresAt fixture = 10:00Z
    auto svc = rig.make();
    auto c = svc.refresh().providers[0];
    CHECK(rig.http.calls == 0);
    REQUIRE(c.lastError.has_value());
    CHECK(c.lastError->code == ErrorCode::TokenExpired);
}

TEST_CASE("usage: claude without credential") {
    Rig rig;
    rig.creds.content.reset();
    auto svc = rig.make();
    auto c = svc.refresh().providers[0];
    CHECK(!c.authenticated);
    REQUIRE(c.lastError.has_value());
    CHECK(c.lastError->code == ErrorCode::NotAuthenticated);
    CHECK(rig.http.calls == 0);
}

TEST_CASE("usage: codex reads latest session event") {
    Rig rig;
    auto svc = rig.make();
    auto x = svc.refresh().providers[1];
    CHECK(x.id == ProviderId::Codex);
    CHECK(x.installed);
    CHECK(x.plan == "Plus");
    REQUIRE(x.windows.size() == 2);
    CHECK(x.windows[0].usedPercent == 88.0);
    CHECK(x.windows[1].usedPercent == 75.0);
    REQUIRE(x.dataAsOf.has_value());
    CHECK(timeutil::formatIso8601(*x.dataAsOf) == "2026-11-28T03:54:13Z");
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
