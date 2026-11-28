#include "ui/format.h"

#include "platform/win_util.h"
#include "util/time.h"

#include <chrono>
#include <cmath>
#include <cstdio>

namespace aum::ui {

std::string localTime(SysSeconds t, SysSeconds now) {
    static const char* kDays[] = {"CN", "T2", "T3", "T4", "T5", "T6", "T7"};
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
    case ErrorCode::NotInstalled: return "Chưa cài đặt";
    case ErrorCode::NotAuthenticated:
        return id == ProviderId::Claude ? "Chưa đăng nhập Claude Code" : "Chưa đăng nhập";
    case ErrorCode::TokenExpired: return "Phiên đăng nhập hết hạn, mở Claude Code để làm mới";
    case ErrorCode::Network: return "Lỗi mạng, đang dùng số ước tính";
    case ErrorCode::Http:
        if (e.httpStatus == 429) {
            return "Bị giới hạn tần suất, thử lại sau";
        }
        return "Máy chủ trả lỗi HTTP " + std::to_string(e.httpStatus);
    case ErrorCode::Parse: return "Định dạng dữ liệu đã thay đổi";
    case ErrorCode::NoData:
        return id == ProviderId::Codex ? "Chưa có số liệu (chạy Codex một lần)" : "Chưa có số liệu";
    case ErrorCode::Io: return "Không đọc được dữ liệu";
    default: return "Lỗi: " + e.message;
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

} // namespace aum::ui
