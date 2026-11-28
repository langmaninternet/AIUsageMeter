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
    REQUIRE(events.size() == 2); // event "premium" với primary null bị bỏ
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
    CHECK(w[1].usedPercent == 75.0); // tuần vẫn còn hiệu lực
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
