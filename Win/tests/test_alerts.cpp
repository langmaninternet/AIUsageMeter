#include "test.h"

#include "usage/alerts.h"
#include "util/time.h"

using namespace aum;

namespace {

UsageSnapshot snap(double pct, const char* resetsAt, Confidence c = Confidence::Official) {
    UsageWindow w;
    w.kind = WindowKind::Session5h;
    w.label = "5h";
    w.usedPercent = pct;
    if (resetsAt) {
        w.resetsAt = timeutil::parseIso8601(resetsAt);
    }
    w.confidence = c;
    ProviderStatus p;
    p.id = ProviderId::Claude;
    p.windows.push_back(w);
    UsageSnapshot s;
    s.providers.push_back(p);
    return s;
}

} // namespace

TEST_CASE("alerts: first observation is silent") {
    AlertTracker t;
    CHECK(t.update(snap(97, "2026-11-28T10:00:00Z")).empty());
    CHECK(t.update(snap(98, "2026-11-28T10:00:00Z")).empty());
}

TEST_CASE("alerts: thresholds fire once each") {
    AlertTracker t;
    t.update(snap(50, "2026-11-28T10:00:00Z"));
    auto a = t.update(snap(81, "2026-11-28T10:00:01Z"));
    REQUIRE(a.size() == 1);
    CHECK(a[0].kind == Alert::Kind::Threshold);
    CHECK(a[0].threshold == 80);
    CHECK(t.update(snap(85, "2026-11-28T10:00:00Z")).empty());
    auto b = t.update(snap(96, "2026-11-28T10:00:00Z"));
    REQUIRE(b.size() == 1);
    CHECK(b[0].threshold == 95);
    CHECK(t.update(snap(99, "2026-11-28T10:00:00Z")).empty());
}

TEST_CASE("alerts: jumping over both thresholds reports the higher one") {
    AlertTracker t;
    t.update(snap(10, "2026-11-28T10:00:00Z"));
    auto a = t.update(snap(97, "2026-11-28T10:00:00Z"));
    REQUIRE(a.size() == 1);
    CHECK(a[0].threshold == 95);
}

TEST_CASE("alerts: reset detected and thresholds re-armed") {
    AlertTracker t;
    t.update(snap(70, "2026-11-28T10:00:00Z"));
    t.update(snap(90, "2026-11-28T10:00:00Z")); // 80
    auto r = t.update(snap(2, "2026-11-28T15:00:00Z"));
    REQUIRE(r.size() == 1);
    CHECK(r[0].kind == Alert::Kind::Reset);
    auto again = t.update(snap(82, "2026-11-28T15:00:00Z"));
    REQUIRE(again.size() == 1);
    CHECK(again[0].threshold == 80);
}

TEST_CASE("alerts: expired window without resetsAt counts as reset") {
    AlertTracker t;
    t.update(snap(60, "2026-11-28T10:00:00Z"));
    auto r = t.update(snap(0, nullptr, Confidence::Estimated));
    REQUIRE(r.size() == 1);
    CHECK(r[0].kind == Alert::Kind::Reset);
}

TEST_CASE("alerts: small jitter in resetsAt is not a reset") {
    AlertTracker t;
    t.update(snap(60, "2026-11-28T10:00:00Z"));
    CHECK(t.update(snap(59, "2026-11-28T10:00:30Z")).empty());
}

TEST_CASE("alerts: unknown confidence ignored") {
    AlertTracker t;
    t.update(snap(10, "2026-11-28T10:00:00Z", Confidence::Unknown));
    CHECK(t.update(snap(99, "2026-11-28T10:00:00Z", Confidence::Unknown)).empty());
}
