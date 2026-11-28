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
    std::string label;                  // "5h", "Week", "Week · Opus"
    std::optional<double> usedPercent;  // 0..100
    std::optional<SysSeconds> resetsAt; // UTC
    std::optional<SysSeconds> startedAt;
    std::optional<int> windowMinutes;
    std::optional<std::int64_t> tokens; // only when estimated from local JSONL
    Confidence confidence = Confidence::Unknown;
};

struct ProviderStatus {
    ProviderId id = ProviderId::Claude;
    bool installed = false;
    bool authenticated = false;
    int runningProcesses = 0;
    std::string plan; // "Max 5x", "Plus"… when known
    std::vector<UsageWindow> windows;
    SysSeconds fetchedAt{};
    std::optional<SysSeconds> dataAsOf; // when the numbers were produced (endpoint answer, cache, last CLI event)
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

// The window closest to its limit (by percent), for the tray / compact mode.
const UsageWindow* mostConstrained(const ProviderStatus& status);

// Numbers read before a window reset are stale: a window whose resetsAt <= now counts as reset (0%, estimated).
void expireWindows(std::vector<UsageWindow>& windows, SysSeconds now);

} // namespace aum
