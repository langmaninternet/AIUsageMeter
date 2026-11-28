#include "test.h"

#include "config/config.h"

using namespace aum;

TEST_CASE("config: defaults from empty object") {
    auto c = configFromJson(json::Value::object());
    CHECK(c.claudeEnabled);
    CHECK(c.codexEnabled);
    CHECK(c.display.taskbarMeter);
    CHECK(c.display.trayIcon == TrayMode::Auto);
    CHECK(!c.widget.x.has_value());
}

TEST_CASE("config: round trip") {
    Config c;
    c.codexEnabled = false;
    c.display.trayIcon = TrayMode::Always;
    c.widget.x = -120; // a monitor on the left has negative coordinates
    c.widget.y = 40;
    c.widget.compact = true;
    auto back = configFromJson(toJson(c));
    CHECK(!back.codexEnabled);
    CHECK(back.display.trayIcon == TrayMode::Always);
    CHECK(back.widget.x == -120);
    CHECK(back.widget.y == 40);
    CHECK(back.widget.compact);
}

TEST_CASE("config: wrong types fall back to defaults") {
    auto doc = json::parse(R"({"providers": {"claude": {"enabled": "yes"}}, "widget": {"x": "left"}})");
    REQUIRE(doc.has_value());
    auto c = configFromJson(*doc);
    CHECK(c.claudeEnabled);
    CHECK(!c.widget.x.has_value());
}

TEST_CASE("config: missing file gives defaults") {
    auto c = loadConfig(aumtest::fixturePath("does-not-exist/config.json"));
    REQUIRE(c.has_value());
    CHECK(c->claudeEnabled);
}
