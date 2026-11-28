#include "ui/format.h"

#include "platform/win_util.h"
#include "util/time.h"

#include <chrono>
#include <cmath>
#include <cstdio>

namespace aum::ui {

std::string localTime(SysSeconds t, SysSeconds now) {
    static const char* kDays[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    std::chrono::local_seconds local;
    try {
        local = std::chrono::current_zone()->to_local(t);
    } catch (...) {
        local = std::chrono::local_seconds{t.time_since_epoch()};
    }
    auto days = std::chrono::floor<std::chrono::days>(local);
    std::chrono::hh_mm_ss hms{local - days};
    char buf[32];
    int h = static_cast<int>(hms.hours().count());
    int m = static_cast<int>(hms.minutes().count());
    if (t - now > std::chrono::hours(24)) {
        std::chrono::weekday wd{days};
        std::snprintf(buf, sizeof buf, "%s %02d:%02d", kDays[wd.c_encoding()], h, m);
    } else {
        std::snprintf(buf, sizeof buf, "%02d:%02d", h, m);
    }
    return buf;
}

std::string countdown(SysSeconds resetsAt, SysSeconds now) {
    return timeutil::formatCountdown(resetsAt - now);
}

std::string percentText(const UsageWindow& w) {
    if (!w.usedPercent) {
        return "—";
    }
    std::string s = std::to_string(static_cast<int>(std::lround(*w.usedPercent))) + "%";
    return w.confidence == Confidence::Estimated ? "~" + s : s;
}

std::string ageText(SysSeconds dataAsOf, SysSeconds now) {
    auto mins = std::chrono::duration_cast<std::chrono::minutes>(now - dataAsOf).count();
    if (mins < 1) {
        return "<1m";
    }
    if (mins < 60) {
        return std::to_string(mins) + "m";
    }
    if (mins < 48 * 60) {
        return std::to_string(mins / 60) + "h";
    }
    return std::to_string(mins / 1440) + "d";
}

std::string errorText(const Error& e, ProviderId id) {
    switch (e.code) {
    case ErrorCode::NotInstalled: return "Not installed";
    case ErrorCode::NotAuthenticated:
        return id == ProviderId::Claude ? "Not signed in to Claude Code" : "Not signed in to Codex";
    case ErrorCode::TokenExpired:
        return id == ProviderId::Claude ? "Sign-in expired, open Claude Code to renew it"
                                        : "Sign-in expired, open Codex to renew it";
    case ErrorCode::Network: return "Network error";
    case ErrorCode::Http:
        if (e.httpStatus == 429) {
            return "Rate limited by the server, retrying later";
        }
        return "Server error (HTTP " + std::to_string(e.httpStatus) + ")";
    case ErrorCode::Parse: return "Data format has changed";
    case ErrorCode::NoData:
        return id == ProviderId::Codex ? "No data yet (run Codex once)" : "No data yet";
    case ErrorCode::Io: return "Cannot read data";
    default: return "Error: " + e.message;
    }
}

std::string compactNumber(long long n) {
    char buf[32];
    if (n >= 1'000'000) {
        std::snprintf(buf, sizeof buf, "%.1fM", static_cast<double>(n) / 1e6);
    } else if (n >= 10'000) {
        std::snprintf(buf, sizeof buf, "%lldk", n / 1000);
    } else {
        std::snprintf(buf, sizeof buf, "%lld", n);
    }
    return buf;
}

std::wstring widen(const std::string& s) {
    return win::widen(s);
}

std::wstring usageSummary(const UsageSnapshot& snap, SysSeconds now) {
    std::wstring tip;
    for (const auto& p : snap.providers) {
        if (!p.installed) {
            continue;
        }
        if (!tip.empty()) {
            tip += L"\n";
        }
        tip += widen(displayName(p.id));
        if (const UsageWindow* w = mostConstrained(p)) {
            tip += L" " + widen(w->label) + L" " + widen(percentText(*w));
            if (w->resetsAt) {
                tip += L" · reset " + widen(localTime(*w->resetsAt, now));
            }
        } else if (p.lastError) {
            tip += L": " + widen(errorText(*p.lastError, p.id));
        }
    }
    return tip.empty() ? std::wstring(L"AIUsageMeter") : tip;
}

} // namespace aum::ui
