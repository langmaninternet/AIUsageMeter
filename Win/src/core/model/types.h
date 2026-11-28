#pragma once

#include "model/error.h"

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace aum {

using SysSeconds = std::chrono::sys_seconds;

enum class ProviderId { Claude, Codex };

enum class WindowKind { Session5h, Weekly, WeeklyModel, Daily, Monthly };

enum class Confidence { Official, Estimated, Unknown };

struct UsageWindow {
    WindowKind kind = WindowKind::Session5h;
    std::string label;                  // "5h", "Tuần", "Tuần · Opus"
    std::optional<double> usedPercent;  // 0..100
    std::optional<SysSeconds> resetsAt; // UTC
    std::optional<SysSeconds> startedAt;
    std::optional<int> windowMinutes;
    std::optional<std::int64_t> tokens; // chỉ có khi tự tính từ JSONL
    Confidence confidence = Confidence::Unknown;
};

struct ProviderStatus {
    ProviderId id = ProviderId::Claude;
    bool installed = false;
    bool authenticated = false;
    int runningProcesses = 0;
    std::string plan; // "Max 5x", "Plus"… nếu biết
    std::vector<UsageWindow> windows;
    SysSeconds fetchedAt{};
    std::optional<SysSeconds> dataAsOf; // thời điểm của số liệu (Codex: event cuối)
    std::optional<Error> lastError;
};

struct UsageSnapshot {
    std::vector<ProviderStatus> providers;
    SysSeconds takenAt{};
};

const char* toString(ProviderId id);
const char* displayName(ProviderId id);
const char* toString(WindowKind kind);
const char* toString(Confidence c);

// Window đang gần giới hạn nhất (theo %), dùng cho tray / chế độ thu gọn.
const UsageWindow* mostConstrained(const ProviderStatus& status);

} // namespace aum
