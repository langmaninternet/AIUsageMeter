#include "test.h"

#include "util/time.h"

using namespace aum;
using namespace std::chrono;

TEST_CASE("time: parse ISO 8601 variants") {
    auto a = timeutil::parseIso8601("2026-11-28T07:50:00.668350+00:00");
    REQUIRE(a.has_value());
    CHECK(timeutil::formatIso8601(*a) == "2026-11-28T07:50:00Z");

    auto b = timeutil::parseIso8601("2026-11-24T01:03:02.112313100Z");
    REQUIRE(b.has_value());
    CHECK(timeutil::formatIso8601(*b) == "2026-11-24T01:03:02Z");

    auto c = timeutil::parseIso8601("2026-11-28T14:50:00+07:00");
    REQUIRE(c.has_value());
    CHECK(*c == *a);

    auto d = timeutil::parseIso8601("2026-11-28T02:50:00-0500");
    REQUIRE(d.has_value());
    CHECK(*d == *a);

    auto e = timeutil::parseIso8601("2026-11-28T07:50:00");
    REQUIRE(e.has_value());
    CHECK(*e == *a);
}

TEST_CASE("time: reject invalid ISO 8601") {
    CHECK(!timeutil::parseIso8601("").has_value());
    CHECK(!timeutil::parseIso8601("2026-13-01T00:00:00Z").has_value());
    CHECK(!timeutil::parseIso8601("2026-02-30T00:00:00Z").has_value());
    CHECK(!timeutil::parseIso8601("2026-11-28T25:00:00Z").has_value());
    CHECK(!timeutil::parseIso8601("2026-11-28T07:50:00Zjunk").has_value());
    CHECK(!timeutil::parseIso8601("not a date").has_value());
}

TEST_CASE("time: unix conversions") {
    CHECK(timeutil::formatIso8601(timeutil::fromUnix(1795854778)) == "2026-11-28T08:32:58Z");
    CHECK(timeutil::formatIso8601(timeutil::fromUnixMillis(1795860000123)) == "2026-11-28T10:00:00Z");
    CHECK(timeutil::toUnix(timeutil::fromUnix(42)) == 42);
}

TEST_CASE("time: countdown format") {
    CHECK(timeutil::formatCountdown(seconds(0)) == "0:00");
    CHECK(timeutil::formatCountdown(seconds(-10)) == "0:00");
    CHECK(timeutil::formatCountdown(seconds(30)) == "0:01");
    CHECK(timeutil::formatCountdown(minutes(102)) == "1:42");
    CHECK(timeutil::formatCountdown(hours(51)) == "2d 3h");
}
