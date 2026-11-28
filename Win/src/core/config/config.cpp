#include "config/config.h"

#include "util/file.h"

#include <system_error>

namespace aum {

namespace {

std::optional<int> optInt(const json::Value& v) {
    if (auto i = v.getInt()) {
        return static_cast<int>(*i);
    }
    return std::nullopt;
}

} // namespace

Config configFromJson(const json::Value& v) {
    Config c;
    const auto& prov = v["providers"];
    c.claudeEnabled = prov["claude"]["enabled"].asBool(c.claudeEnabled);
    c.codexEnabled = prov["codex"]["enabled"].asBool(c.codexEnabled);

    const auto& d = v["display"];
    c.display.taskbarMeter = d["taskbarMeter"].asBool(c.display.taskbarMeter);
    c.display.widgetsBoard = d["widgetsBoard"].asBool(c.display.widgetsBoard);
    c.display.desktopWidget = d["desktopWidget"].asBool(c.display.desktopWidget);
    c.display.trayIcon = d["trayIcon"].asString() == "always" ? TrayMode::Always : TrayMode::Auto;

    const auto& w = v["widget"];
    c.widget.x = optInt(w["x"]);
    c.widget.y = optInt(w["y"]);
    c.widget.alwaysOnTop = w["alwaysOnTop"].asBool(c.widget.alwaysOnTop);
    c.widget.compact = w["compact"].asBool(c.widget.compact);

    c.autoStart = v["autoStart"].asBool(c.autoStart);
    return c;
}

json::Value toJson(const Config& c) {
    auto v = json::Value::object();
    auto prov = json::Value::object();
    prov.set("claude", json::Value::object().set("enabled", c.claudeEnabled));
    prov.set("codex", json::Value::object().set("enabled", c.codexEnabled));
    v.set("providers", std::move(prov));

    auto d = json::Value::object();
    d.set("taskbarMeter", c.display.taskbarMeter);
    d.set("widgetsBoard", c.display.widgetsBoard);
    d.set("desktopWidget", c.display.desktopWidget);
    d.set("trayIcon", c.display.trayIcon == TrayMode::Always ? "always" : "auto");
    v.set("display", std::move(d));

    auto w = json::Value::object();
    w.set("x", c.widget.x ? json::Value(*c.widget.x) : json::Value());
    w.set("y", c.widget.y ? json::Value(*c.widget.y) : json::Value());
    w.set("alwaysOnTop", c.widget.alwaysOnTop);
    w.set("compact", c.widget.compact);
    v.set("widget", std::move(w));

    v.set("autoStart", c.autoStart);
    return v;
}

Result<Config> loadConfig(const std::filesystem::path& file) {
    std::error_code ec;
    if (!std::filesystem::exists(file, ec)) {
        return Config{};
    }
    auto text = fileutil::readFile(file, 1u << 20);
    if (!text) {
        return std::unexpected(text.error());
    }
    auto doc = json::parse(*text);
    if (!doc) {
        return std::unexpected(doc.error());
    }
    return configFromJson(*doc);
}

Result<void> saveConfig(const std::filesystem::path& file, const Config& c) {
    return fileutil::writeFileAtomic(file, json::dump(toJson(c), 2) + "\n");
}

} // namespace aum
