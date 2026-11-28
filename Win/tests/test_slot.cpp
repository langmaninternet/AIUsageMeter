#include "test.h"

#include "util/slot.h"

using namespace aum::slot;

TEST_CASE("slot: prefer gap next to the tray, right aligned") {
    // App buttons 271..900, tray starts at 1386.
    auto x = findSlot({{10, 54}, {271, 900}}, 0, 1386, 96, 10);
    REQUIRE(x.has_value());
    CHECK(*x == 1386 - 10 - 96);
}

TEST_CASE("slot: fall back to left gap when right gap too narrow") {
    // Real measurements: Widgets 10..54, Start + apps 271..1328, tray 1386 → right gap 58px.
    auto x = findSlot({{10, 54}, {271, 316}, {316, 1328}}, 0, 1386, 96, 10);
    REQUIRE(x.has_value());
    CHECK(*x == 271 - 10 - 96); // right-aligned in the left gap, next to Start
}

TEST_CASE("slot: no room anywhere") {
    CHECK(!findSlot({{0, 500}, {520, 1000}}, 0, 1000, 96, 10).has_value());
    CHECK(!findSlot({}, 0, 50, 96, 10).has_value());
}

TEST_CASE("slot: empty taskbar uses the right side") {
    auto x = findSlot({}, 0, 1000, 100, 8);
    REQUIRE(x.has_value());
    CHECK(*x == 1000 - 8 - 100);
}

TEST_CASE("slot: overlapping and unsorted intervals are merged") {
    auto x = findSlot({{600, 980}, {100, 300}, {250, 620}}, 0, 1000, 60, 10);
    REQUIRE(x.has_value()); // right gap 980..1000 too narrow → left gap 0..100
    CHECK(*x == 100 - 10 - 60);
}

TEST_CASE("slot: gap at the taskbar's left edge needs no left margin") {
    auto x = findSlot({{80, 1000}}, 0, 1000, 70, 10);
    REQUIRE(x.has_value());
    CHECK(*x == 0);
    CHECK(!findSlot({{79, 1000}}, 0, 1000, 70, 10).has_value());
}

TEST_CASE("slot: stickTo keeps the current gap even when another gap is preferred") {
    // Gaps: 0..100 (left) and 900..1000 (right, normally preferred).
    std::vector<Interval> occ{{100, 900}};
    auto x = findSlot(occ, 0, 1000, 60, 10, 50);
    REQUIRE(x.has_value());
    CHECK(*x == 100 - 10 - 60);
    CHECK(!findSlot(occ, 0, 1000, 95, 10, 50).has_value()); // does not fit there → no slot (caller falls back)
    CHECK(!findSlot(occ, 0, 1000, 60, 10, 500).has_value()); // point inside occupied space
}
