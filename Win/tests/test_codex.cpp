#include "test.h"

#include "providers/codex/codex_parse.h"
#include "util/file.h"
#include "util/time.h"

using namespace aum;

namespace {
SysSeconds at(const char* iso) {
    return *timeutil::parseIso8601(iso);
}

std::vector<codex::RateLimitEvent> loadEvents() {
    std::vector<codex::RateLimitEvent> out;
    fileutil::forEachLine(aumtest::readFixture("codex/rollout.jsonl"), [&](std::string_view line) {
        if (auto e = codex::parseJsonlLine(line)) {
            out.push_back(*e);
        }
        return true;
    });
    return out;
}
} // namespace

TEST_CASE("codex: parse token_count events, skip non-codex limit_id") {
    auto events = loadEvents();
    REQUIRE(events.size() == 2); // the "premium" event with a null primary is skipped
    const auto& last = events.back();
    CHECK(timeutil::formatIso8601(last.timestamp) == "2026-11-28T03:54:13Z");
    CHECK(last.planType == "plus");
    REQUIRE(last.limits.size() == 2);
    CHECK(last.limits[0].usedPercent == 88.0);
    CHECK(last.limits[0].windowMinutes == 300);
    CHECK(timeutil::formatIso8601(*last.limits[0].resetsAt) == "2026-11-28T08:32:58Z");
}

TEST_CASE("codex: windows classified by window_minutes") {
    auto ev = loadEvents().back();
    auto w = codex::toWindows(ev, at("2026-11-28T04:00:00Z"));
    REQUIRE(w.size() == 2);
    CHECK(w[0].kind == WindowKind::Session5h);
    CHECK(w[0].label == "5h");
    CHECK(w[0].usedPercent == 88.0);
    CHECK(w[0].confidence == Confidence::Official);
    CHECK(timeutil::formatIso8601(*w[0].startedAt) == "2026-11-28T03:32:58Z");
    CHECK(w[1].kind == WindowKind::Weekly);
    CHECK(w[1].usedPercent == 75.0);
}

TEST_CASE("codex: expired window counts as reset") {
    auto ev = loadEvents().back();
    auto w = codex::toWindows(ev, at("2026-11-28T09:00:00Z"));
    REQUIRE(w.size() == 2);
    CHECK(w[0].usedPercent == 0.0);
    CHECK(!w[0].resetsAt.has_value());
    CHECK(w[0].confidence == Confidence::Estimated);
    CHECK(w[1].usedPercent == 75.0); // the weekly window is still valid
}

TEST_CASE("codex: legacy resets_in_seconds") {
    auto ev = codex::parseJsonlLine(
        R"({"timestamp":"2026-11-28T03:00:00Z","type":"event_msg","payload":{"type":"token_count","rate_limits":{"primary":{"used_percent":10,"window_minutes":300,"resets_in_seconds":3600}}}})");
    REQUIRE(ev.has_value());
    CHECK(timeutil::formatIso8601(*ev->limits[0].resetsAt) == "2026-11-28T04:00:00Z");
}

TEST_CASE("codex: malformed lines are ignored") {
    CHECK(!codex::parseJsonlLine("garbage \"rate_limits\"").has_value());
    CHECK(!codex::parseJsonlLine(
               R"({"timestamp":"bad","type":"event_msg","payload":{"type":"token_count","rate_limits":{"primary":{"used_percent":1,"window_minutes":300}}}})")
               .has_value());
    CHECK(!codex::parseJsonlLine(
               R"({"timestamp":"2026-11-28T03:00:00Z","type":"event_msg","payload":{"type":"token_count","rate_limits":{"primary":{"used_percent":1}}}})")
               .has_value());
}

TEST_CASE("codex: live usage endpoint answer") {
    auto now = at("2026-11-28T08:17:34Z");
    auto ev = codex::parseLiveUsage(aumtest::readFixture("codex/live_usage.json"), now);
    REQUIRE(ev.has_value());
    CHECK(ev->planType == "plus");
    CHECK(ev->timestamp == now);
    REQUIRE(ev->limits.size() == 2);
    CHECK(ev->limits[0].usedPercent == 100.0);
    CHECK(ev->limits[0].windowMinutes == 300);
    CHECK(timeutil::formatIso8601(*ev->limits[0].resetsAt) == "2026-11-28T08:32:58Z");
    CHECK(ev->limits[1].windowMinutes == 10080);
    auto w = codex::toWindows(*ev, now);
    CHECK(w[1].label == "Week");
    CHECK(!codex::parseLiveUsage("{}", now).has_value());
    CHECK(!codex::parseLiveUsage("garbage", now).has_value());
}

TEST_CASE("codex: live answer with reset_after_seconds only") {
    auto now = at("2026-11-28T08:00:00Z");
    auto ev = codex::parseLiveUsage(
        R"({"rate_limit":{"primary_window":{"used_percent":5,"limit_window_seconds":18000,"reset_after_seconds":600}}})", now);
    REQUIRE(ev.has_value());
    CHECK(timeutil::formatIso8601(*ev->limits[0].resetsAt) == "2026-11-28T08:10:00Z");
}

TEST_CASE("codex: auth.json token and account") {
    auto now = at("2026-11-28T08:00:00Z");
    auto a = codex::parseAuth(aumtest::readFixture("codex/auth.json"), now);
    REQUIRE(a.has_value());
    CHECK(!a->accessToken.empty());
    CHECK(a->accountId == "00000000-fake-account");
    // exp 2100-01-01 → expired far in the future
    CHECK(!codex::parseAuth(aumtest::readFixture("codex/auth.json"), at("2100-01-01T00:00:00Z")).has_value());
    CHECK(!codex::parseAuth(R"({"auth_mode":"apikey","OPENAI_API_KEY":"x"})", now).has_value());
    CHECK(!codex::parseAuth(R"({"tokens":{"access_token":"not-a-jwt","account_id":"a"}})", now).has_value());
}
