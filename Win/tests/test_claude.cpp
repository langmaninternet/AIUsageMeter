#include "test.h"

#include "providers/claude/claude_parse.h"
#include "util/file.h"
#include "util/time.h"

using namespace aum;
using namespace std::chrono;

namespace {
SysSeconds at(const char* iso) {
    return *timeutil::parseIso8601(iso);
}
} // namespace

TEST_CASE("claude: parse credentials (expiresAt in ms)") {
    auto c = claude::parseCredentials(aumtest::readFixture("claude/credentials.json"));
    REQUIRE(c.has_value());
    CHECK(!c->accessToken.empty());
    REQUIRE(c->expiresAt.has_value());
    CHECK(timeutil::formatIso8601(*c->expiresAt) == "2026-11-28T10:00:00Z");
    CHECK(c->subscriptionType == "max");
    CHECK(claude::planDisplayName(c->subscriptionType, c->rateLimitTier) == "Max 5x");
}

TEST_CASE("claude: credential errors do not leak content") {
    auto bad = claude::parseCredentials("{\"claudeAiOauth\": {\"accessToken\": \"\"}}");
    REQUIRE(!bad.has_value());
    CHECK(bad.error().code == ErrorCode::NotAuthenticated);
    auto broken = claude::parseCredentials("{\"claudeAiOauth\": {\"accessToken\": \"SECRET\"");
    REQUIRE(!broken.has_value());
    CHECK(broken.error().message.find("SECRET") == std::string::npos);
}

TEST_CASE("claude: plan display names") {
    CHECK(claude::planDisplayName("pro", "") == "Pro");
    CHECK(claude::planDisplayName("max", "default_claude_max_20x") == "Max 20x");
    CHECK(claude::planDisplayName("team", "default_raven") == "Team");
    CHECK(claude::planDisplayName("", "x").empty());
}

TEST_CASE("claude: parse usage response") {
    auto w = claude::parseUsageResponse(aumtest::readFixture("claude/usage_response.json"));
    REQUIRE(w.has_value());
    REQUIRE(w->size() == 3); // five_hour, seven_day, seven_day_opus (sonnet = null)
    const auto& s = (*w)[0];
    CHECK(s.kind == WindowKind::Session5h);
    CHECK(s.usedPercent == 50.0);
    CHECK(s.confidence == Confidence::Official);
    REQUIRE(s.resetsAt.has_value());
    CHECK(timeutil::formatIso8601(*s.resetsAt) == "2026-11-28T07:50:00Z");
    CHECK(timeutil::formatIso8601(*s.startedAt) == "2026-11-28T02:50:00Z");
    CHECK((*w)[1].kind == WindowKind::Weekly);
    CHECK((*w)[1].usedPercent == 34.0);
    CHECK((*w)[2].kind == WindowKind::WeeklyModel);
    CHECK((*w)[2].label == "Week · Opus");
}

TEST_CASE("claude: usage response edge cases") {
    CHECK(!claude::parseUsageResponse("not json").has_value());
    CHECK(!claude::parseUsageResponse("[]").has_value());
    auto none = claude::parseUsageResponse(R"({"five_hour": null, "seven_day": null})");
    REQUIRE(!none.has_value());
    CHECK(none.error().code == ErrorCode::NoData);
    auto noUtil = claude::parseUsageResponse(R"({"five_hour": {"resets_at": "2026-11-28T07:50:00Z"}})");
    REQUIRE(noUtil.has_value());
    CHECK((*noUtil)[0].confidence == Confidence::Unknown);
    auto over = claude::parseUsageResponse(R"({"five_hour": {"utilization": 130}})");
    REQUIRE(over.has_value());
    CHECK((*over)[0].usedPercent == 100.0);
}

TEST_CASE("claude: JSONL lines") {
    std::vector<claude::AssistantEvent> events;
    fileutil::forEachLine(aumtest::readFixture("claude/session.jsonl"), [&](std::string_view line) {
        if (auto e = claude::parseJsonlLine(line)) {
            events.push_back(*e);
        }
        return true;
    });
    REQUIRE(events.size() == 4); // 2 lines with the same msg_fake_01 + 2 other messages; user and broken lines skipped
    CHECK(events[0].messageId == "msg_fake_01");
    CHECK(events[0].tokens == 1130);
}

TEST_CASE("claude: estimate session window with dedup") {
    std::vector<claude::AssistantEvent> events;
    fileutil::forEachLine(aumtest::readFixture("claude/session.jsonl"), [&](std::string_view line) {
        if (auto e = claude::parseJsonlLine(line)) {
            events.push_back(*e);
        }
        return true;
    });
    // 05:00: window 03:00:10 → 08:00:10, includes msg_01 (counted once) + msg_02.
    auto est = claude::estimateSessionWindow(events, at("2026-11-28T05:00:00Z"));
    REQUIRE(est.windowEnd.has_value());
    CHECK(timeutil::formatIso8601(*est.windowStart) == "2026-11-28T03:00:10Z");
    CHECK(timeutil::formatIso8601(*est.windowEnd) == "2026-11-28T08:00:10Z");
    CHECK(est.tokens == 1140);
    CHECK(est.messages == 2);

    // 09:00: event at 08:10 opens a new window 08:10 → 13:10.
    auto est2 = claude::estimateSessionWindow(events, at("2026-11-28T09:00:00Z"));
    REQUIRE(est2.windowEnd.has_value());
    CHECK(timeutil::formatIso8601(*est2.windowStart) == "2026-11-28T08:10:00Z");
    CHECK(est2.tokens == 10);

    // 08:05: old window has ended, no new event yet → no window.
    auto gap = claude::estimateSessionWindow(events, at("2026-11-28T08:05:00Z"));
    CHECK(!gap.windowEnd.has_value());

    // Rounded to 10 minutes: 03:00:10 → 03:00:00.
    auto rounded = claude::estimateSessionWindow(events, at("2026-11-28T05:00:00Z"), 300, 10);
    CHECK(timeutil::formatIso8601(*rounded.windowStart) == "2026-11-28T03:00:00Z");
}

TEST_CASE("claude: ~/.claude.json cache and plan") {
    auto cfg = claude::parseClaudeConfig(aumtest::readFixture("claude/claude.json"));
    REQUIRE(cfg.has_value());
    CHECK(cfg->plan == "Team Standard");
    REQUIRE(cfg->cachedAt.has_value());
    CHECK(timeutil::formatIso8601(*cfg->cachedAt) == "2026-11-28T05:00:00Z");
    REQUIRE(cfg->cachedWindows.size() == 2);
    CHECK(cfg->cachedWindows[0].usedPercent == 40.0);
    CHECK(cfg->cachedWindows[1].label == "Week");
    CHECK(!claude::parseClaudeConfig("not json").has_value());
    auto empty = claude::parseClaudeConfig("{}");
    REQUIRE(empty.has_value());
    CHECK(empty->cachedWindows.empty());
}

TEST_CASE("claude: plan from oauthAccount") {
    CHECK(claude::planFromAccount("claude_team", "team_standard", "default_raven") == "Team Standard");
    CHECK(claude::planFromAccount("claude_max", "", "default_claude_max_20x") == "Max 20x");
    CHECK(claude::planFromAccount("claude_pro", "", "") == "Pro");
    CHECK(claude::planFromAccount("", "", "").empty());
}

TEST_CASE("claude: token usable only with more than a minute left") {
    claude::Credentials c;
    c.accessToken = "x";
    auto now = at("2026-11-28T05:00:00Z");
    c.expiresAt = now + seconds(30);
    CHECK(!claude::tokenUsable(c, now));
    c.expiresAt = now + seconds(120);
    CHECK(claude::tokenUsable(c, now));
    c.expiresAt.reset();
    CHECK(claude::tokenUsable(c, now));
}
