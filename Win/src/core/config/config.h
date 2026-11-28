#pragma once

// config.json (Win: %APPDATA%\AIUsageMeter\config.json). Phần "schedule" sẽ thêm ở M3 (docs/04-scheduler.md).

#include "model/error.h"
#include "util/json.h"

#include <filesystem>
#include <optional>
#include <string>

namespace aum {

enum class TrayMode { Auto, Always };

struct DisplayConfig {
    bool taskbarMeter = true;
    bool widgetsBoard = true;
    bool desktopWidget = true;
    TrayMode trayIcon = TrayMode::Auto;
};

struct WidgetConfig {
    std::optional<int> x, y; // vị trí (pixel màn hình); trống = góc dưới phải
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

// File không tồn tại → Config mặc định. File hỏng → lỗi Parse (caller dùng mặc định và không ghi đè file).
Result<Config> loadConfig(const std::filesystem::path& file);
Result<void> saveConfig(const std::filesystem::path& file, const Config& c);

} // namespace aum
