#pragma once

// config.json (Win: %APPDATA%\AIUsageMeter\config.json). The "schedule" section comes in M3 (docs/04-scheduler.md).

#include "model/error.h"
#include "util/json.h"

#include <filesystem>
#include <optional>
#include <string>

namespace aum {

struct DisplayConfig {
    bool taskbarMeter = true;
    bool widgetsBoard = true;
    bool desktopWidget = true;
    // The tray icon is always shown (docs/05-ui-widget.md#windows-display-surfaces); no option.
};

struct WidgetConfig {
    std::optional<int> x, y; // position (screen pixels); empty = bottom-right corner
    bool alwaysOnTop = false;
    bool compact = false;
};

struct Config {
    bool claudeEnabled = true;
    bool codexEnabled = true;
    DisplayConfig display;
    WidgetConfig widget;
    bool autoStart = false;
};

Config configFromJson(const json::Value& v);
json::Value toJson(const Config& c);

// Missing file → default Config. Corrupt file → Parse error (caller uses defaults and does not overwrite the file).
Result<Config> loadConfig(const std::filesystem::path& file);
Result<void> saveConfig(const std::filesystem::path& file, const Config& c);

} // namespace aum
