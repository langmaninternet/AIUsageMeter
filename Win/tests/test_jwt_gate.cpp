#include "test.h"

#include "usage/live_gate.h"
#include "util/jwt.h"
#include "util/time.h"

using namespace aum;
using namespace std::chrono;

TEST_CASE("jwt: base64url decode") {
    CHECK(jwt::base64UrlDecode("aGVsbG8") == std::optional<std::string>("hello"));
    CHECK(jwt::base64UrlDecode("aGVsbG8=") == std::optional<std::string>("hello"));
    CHECK(jwt::base64UrlDecode("-_8") == std::optional<std::string>("\xfb\xff"));
    CHECK(!jwt::base64UrlDecode("a").has_value());
    CHECK(!jwt::base64UrlDecode("ab$c").has_value());
}

TEST_CASE("jwt: expiry claim") {
    // {"alg":"none"}.{"exp":4102444800}.sig
    CHECK(jwt::expiry("eyJhbGciOiJub25lIn0.eyJleHAiOjQxMDI0NDQ4MDB9.sig") == 4102444800LL);
    CHECK(!jwt::expiry("no-dots").has_value());
    CHECK(!jwt::expiry("a.!!!.c").has_value());
    CHECK(!jwt::expiry("eyJhbGciOiJub25lIn0.eyJzdWIiOiJ4In0.sig").has_value()); // no exp
}

TEST_CASE("live gate: pace and back-off") {
    LiveGate g;
    auto t = *timeutil::parseIso8601("2026-11-28T08:00:00Z");
    CHECK(g.due(t));
    g.done(t, 200);
    CHECK(!g.due(t + minutes(4)));
    CHECK(g.due(t + minutes(5)));
    g.done(t, 429);
    CHECK(g.nextAt() == t + minutes(5));
    g.done(t, 500);
    CHECK(g.nextAt() == t + minutes(10));
    g.done(t, -1);
    CHECK(g.nextAt() == t + minutes(20));
    g.done(t, -1);
    g.done(t, -1);
    CHECK(g.nextAt() == t + minutes(60)); // capped
    g.done(t, -1);
    CHECK(g.nextAt() == t + minutes(60));
    g.done(t, 0); // no token: normal pace, failures cleared
    CHECK(g.failures() == 0);
    CHECK(g.nextAt() == t + minutes(5));
}
