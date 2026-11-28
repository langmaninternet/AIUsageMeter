#include "app/status_cli.h"

#include "model/snapshot_json.h"
#include "util/time.h"

#include <windows.h>

#include <chrono>
#include <cstdio>
#include <string>

namespace aum::app {

namespace {

// exe là GUI subsystem: nếu stdout đã được chuyển hướng (pipe/file) thì ghi vào đó,
// nếu không thì gắn vào console của tiến trình cha.
HANDLE outputHandle() {
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    if (h && h != INVALID_HANDLE_VALUE && GetFileType(h) != FILE_TYPE_UNKNOWN) {
        return h;
    }
    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
        return CreateFileW(L"CONOUT$", GENERIC_WRITE, FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    }
    return INVALID_HANDLE_VALUE;
}

void write(HANDLE h, const std::string& s) {
    if (h == INVALID_HANDLE_VALUE) {
        return;
    }
    DWORD mode = 0;
    if (GetConsoleMode(h, &mode)) {
        // Console: dùng WriteConsoleW để tiếng Việt hiển thị đúng bất kể code page.
        int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
        std::wstring w(static_cast<std::size_t>(n), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
        DWORD written = 0;
        WriteConsoleW(h, w.data(), static_cast<DWORD>(w.size()), &written, nullptr);
    } else {
        DWORD written = 0;
        WriteFile(h, s.data(), static_cast<DWORD>(s.size()), &written, nullptr);
    }
}

// "14:50" nếu trong 24h tới, "T2 14:00" (thứ + giờ) nếu xa hơn.
std::string localTime(SysSeconds t, SysSeconds now) {
    static const char* kDays[] = {"CN", "T2", "T3", "T4", "T5", "T6", "T7"};
    auto local = std::chrono::current_zone()->to_local(t);
    auto days = std::chrono::floor<std::chrono::days>(local);
    std::chrono::hh_mm_ss hms{local - days};
    char buf[32];
    if (t - now > std::chrono::hours(24)) {
        std::chrono::weekday wd{days};
        std::snprintf(buf, sizeof buf, "%s %02d:%02d", kDays[wd.c_encoding()], static_cast<int>(hms.hours().count()),
                      static_cast<int>(hms.minutes().count()));
    } else {
        std::snprintf(buf, sizeof buf, "%02d:%02d", static_cast<int>(hms.hours().count()),
                      static_cast<int>(hms.minutes().count()));
    }
    return buf;
}

// Đệm theo số ký tự Unicode (printf %-Ns đếm byte nên lệch với chữ có dấu).
std::string pad(const std::string& s, std::size_t width) {
    std::size_t chars = 0;
    for (unsigned char c : s) {
        chars += (c & 0xC0) != 0x80;
    }
    return chars >= width ? s : s + std::string(width - chars, ' ');
}

std::string formatText(const UsageSnapshot& snap) {
    std::string out;
    char line[256];
    for (const auto& p : snap.providers) {
        std::snprintf(line, sizeof line, "%s %-12s %-8s", p.runningProcesses > 0 ? "*" : " ", displayName(p.id),
                      p.plan.c_str());
        out += line;
        if (p.runningProcesses > 0) {
            out += " (" + std::to_string(p.runningProcesses) + " running)";
        }
        if (p.dataAsOf && snap.takenAt - *p.dataAsOf > std::chrono::minutes(2)) {
            auto mins = std::chrono::duration_cast<std::chrono::minutes>(snap.takenAt - *p.dataAsOf).count();
            out += "  [data " + std::to_string(mins) + " min old]";
        }
        out += "\n";
        for (const auto& w : p.windows) {
            const char* est = w.confidence == Confidence::Estimated ? "~" : " ";
            std::string pct = w.usedPercent ? std::to_string(static_cast<int>(*w.usedPercent + 0.5)) + "%" : "—";
            std::string reset;
            if (w.resetsAt) {
                reset = "reset in " + timeutil::formatCountdown(*w.resetsAt - snap.takenAt) + " (" +
                        localTime(*w.resetsAt, snap.takenAt) + ")";
            }
            out += "    " + pad(w.label, 14) + " " + est + pad(pct, 5) + " " + reset;
            if (w.tokens) {
                out += "  " + std::to_string(*w.tokens) + " tokens";
            }
            out += "\n";
        }
        if (p.lastError) {
            out += "    ! " + std::string(toString(p.lastError->code)) + ": " + p.lastError->message + "\n";
        }
    }
    return out;
}

} // namespace

int runStatus(UsageService& service, bool asJson) {
    auto snap = service.refresh();
    HANDLE h = outputHandle();
    write(h, asJson ? json::dump(toJson(snap), 2) + "\n" : formatText(snap));
    return 0;
}

void printUsage() {
    write(outputHandle(), "AIUsageMeter\n"
                          "  aum.exe                  run the widget\n"
                          "  aum.exe --status         print usage of all providers\n"
                          "  aum.exe --status --json  print usage as JSON\n");
}

} // namespace aum::app
