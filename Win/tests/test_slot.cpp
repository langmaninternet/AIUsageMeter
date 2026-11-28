#include "test.h"

#include "util/slot.h"

using namespace aum::slot;

TEST_CASE("slot: prefer gap next to the tray, right aligned") {
    // Nút ứng dụng 271..900, khay bắt đầu 1386.
    auto x = findSlot({{10, 54}, {271, 900}}, 0, 1386, 96, 10);
    REQUIRE(x.has_value());
    CHECK(*x == 1386 - 10 - 96);
}

TEST_CASE("slot: fall back to left gap when right gap too narrow") {
    // Số liệu thật: Widgets 10..54, Start + app 271..1328, khay 1386 → khe phải 58px.
    auto x = findSlot({{10, 54}, {271, 316}, {316, 1328}}, 0, 1386, 96, 10);
    REQUIRE(x.has_value());
    CHECK(*x == 54 + 10);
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
    REQUIRE(x.has_value()); // khe phải 980..1000 quá hẹp → khe trái 0..100
    CHECK(*x == 0);
}

TEST_CASE("slot: left aligned gap starting at range edge needs no left margin") {
    auto x = findSlot({{80, 1000}}, 0, 1000, 70, 10);
    REQUIRE(x.has_value());
    CHECK(*x == 0);
}
