#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace aum::timeutil {

using SysSeconds = std::chrono::sys_seconds;

// ISO 8601: "2026-11-28T07:50:00Z", "...00.668350+00:00", "...02.112313100Z", "+07:00", "-0500".
// Fractional seconds are truncated (rounded down). No offset means UTC.
std::optional<SysSeconds> parseIso8601(std::string_view s);

// "2026-11-28T07:50:00Z"
std::string formatIso8601(SysSeconds t);

inline SysSeconds fromUnix(std::int64_t seconds) {
    return SysSeconds{std::chrono::seconds{seconds}};
}

inline SysSeconds fromUnixMillis(std::int64_t ms) {
    return SysSeconds{std::chrono::seconds{ms / 1000}};
}

inline std::int64_t toUnix(SysSeconds t) {
    return t.time_since_epoch().count();
}

// "1:42" (hours:minutes) for spans < 24h, "2d 3h" if longer. Negative returns "0:00".
std::string formatCountdown(std::chrono::seconds remaining);

} // namespace aum::timeutil
