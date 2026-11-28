#include "util/time.h"

#include <cstdio>

namespace aum::timeutil {

namespace {

bool readInt(std::string_view s, std::size_t& pos, int digits, int& out) {
    if (pos + static_cast<std::size_t>(digits) > s.size()) {
        return false;
    }
    out = 0;
    for (int i = 0; i < digits; ++i) {
        char c = s[pos++];
        if (c < '0' || c > '9') {
            return false;
        }
        out = out * 10 + (c - '0');
    }
    return true;
}

bool expect(std::string_view s, std::size_t& pos, char c) {
    if (pos < s.size() && s[pos] == c) {
        ++pos;
        return true;
    }
    return false;
}

} // namespace

std::optional<SysSeconds> parseIso8601(std::string_view s) {
    using namespace std::chrono;
    std::size_t pos = 0;
    int y = 0, mo = 0, d = 0, h = 0, mi = 0, sec = 0;
    if (!readInt(s, pos, 4, y) || !expect(s, pos, '-') || !readInt(s, pos, 2, mo) || !expect(s, pos, '-') ||
        !readInt(s, pos, 2, d)) {
        return std::nullopt;
    }
    if (pos < s.size() && (s[pos] == 'T' || s[pos] == 't' || s[pos] == ' ')) {
        ++pos;
        if (!readInt(s, pos, 2, h) || !expect(s, pos, ':') || !readInt(s, pos, 2, mi)) {
            return std::nullopt;
        }
        if (expect(s, pos, ':') && !readInt(s, pos, 2, sec)) {
            return std::nullopt;
        }
        if (pos < s.size() && (s[pos] == '.' || s[pos] == ',')) {
            ++pos;
            while (pos < s.size() && s[pos] >= '0' && s[pos] <= '9') {
                ++pos;
            }
        }
    }
    int offsetMinutes = 0;
    if (pos < s.size()) {
        char c = s[pos];
        if (c == 'Z' || c == 'z') {
            ++pos;
        } else if (c == '+' || c == '-') {
            ++pos;
            int oh = 0, om = 0;
            if (!readInt(s, pos, 2, oh)) {
                return std::nullopt;
            }
            expect(s, pos, ':');
            if (pos < s.size() && !readInt(s, pos, 2, om)) {
                return std::nullopt;
            }
            offsetMinutes = (oh * 60 + om) * (c == '-' ? -1 : 1);
        }
    }
    if (pos != s.size()) {
        return std::nullopt;
    }
    year_month_day ymd{year{y}, month{static_cast<unsigned>(mo)}, day{static_cast<unsigned>(d)}};
    if (!ymd.ok() || h > 23 || mi > 59 || sec > 60) {
        return std::nullopt;
    }
    auto t = sys_days{ymd} + hours{h} + minutes{mi} + seconds{sec} - minutes{offsetMinutes};
    return time_point_cast<seconds>(t);
}

std::string formatIso8601(SysSeconds t) {
    using namespace std::chrono;
    auto days = floor<std::chrono::days>(t);
    year_month_day ymd{days};
    hh_mm_ss hms{t - days};
    char buf[32];
    std::snprintf(buf, sizeof buf, "%04d-%02u-%02uT%02d:%02d:%02dZ", static_cast<int>(ymd.year()),
                  static_cast<unsigned>(ymd.month()), static_cast<unsigned>(ymd.day()),
                  static_cast<int>(hms.hours().count()), static_cast<int>(hms.minutes().count()),
                  static_cast<int>(hms.seconds().count()));
    return buf;
}

std::string formatCountdown(std::chrono::seconds remaining) {
    long long total = remaining.count();
    if (total < 0) {
        total = 0;
    }
    long long minutesTotal = (total + 59) / 60; // round up so 0:00 is not shown while seconds remain
    long long h = minutesTotal / 60;
    long long m = minutesTotal % 60;
    char buf[32];
    if (h >= 24) {
        std::snprintf(buf, sizeof buf, "%lldd %lldh", h / 24, h % 24);
    } else {
        std::snprintf(buf, sizeof buf, "%lld:%02lld", h, m);
    }
    return buf;
}

} // namespace aum::timeutil
