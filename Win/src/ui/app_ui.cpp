#include "ui/app_ui.h"

#include "config/config.h"
#include "ui/format.h"
#include "ui/taskbar_meter.h"
#include "ui/tray_icon.h"
#include "ui/widget_window.h"
#include "usage/alerts.h"

#include <objbase.h>
#include <shellapi.h>

#include <chrono>
#include <memory>

namespace aum::ui {

namespace {

constexpr wchar_t kHostClass[] = L"AIUsageMeter.Host";
constexpr wchar_t kMutexName[] = L"Local\\AIUsageMeter.SingleInstance";
constexpr wchar_t kRunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kRunValue[] = L"AIUsageMeter";

constexpr UINT WM_APP_SNAPSHOT = WM_APP + 1; // lParam = UsageSnapshot* (heap, host giải phóng)
constexpr UINT WM_APP_TRAY = WM_APP + 2;
constexpr UINT WM_APP_SHOW = WM_APP + 3; // instance thứ hai yêu cầu hiện widget
constexpr UINT_PTR kMinuteTimer = 1;

enum MenuId : UINT {
    IdRefresh = 100,
    IdShowWidget,
    IdTaskbarMeter,
    IdTopmost,
    IdCompact,
    IdAutoStart,
    IdOpenConfig,
    IdExit,
};

SysSeconds nowSeconds() {
    return std::chrono::time_point_cast<std::chrono::seconds>(std::chrono::system_clock::now());
}

std::wstring exePath() {
    wchar_t buf[MAX_PATH * 2];
    DWORD n = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
    return std::wstring(buf, n);
}

bool autoStartEnabled() {
    wchar_t buf[MAX_PATH * 2];
    DWORD size = sizeof buf;
    if (RegGetValueW(HKEY_CURRENT_USER, kRunKey, kRunValue, RRF_RT_REG_SZ, nullptr, buf, &size) != ERROR_SUCCESS) {
        return false;
    }
    return std::wstring(buf).find(exePath()) != std::wstring::npos;
}

void setAutoStart(bool enable) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS) {
        return;
    }
    if (enable) {
        std::wstring cmd = L"\"" + exePath() + L"\"";
        RegSetValueExW(key, kRunValue, 0, REG_SZ, reinterpret_cast<const BYTE*>(cmd.c_str()),
                       static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t)));
    } else {
        RegDeleteValueW(key, kRunValue);
    }
    RegCloseKey(key);
}

// Hẹn timer tới đầu phút kế tiếp để đồng hồ đếm ngược đổi đúng lúc (CPU ~0% giữa các lần).
void armMinuteTimer(HWND hwnd) {
    auto now = std::chrono::system_clock::now();
    auto next = std::chrono::ceil<std::chrono::minutes>(now + std::chrono::milliseconds(1));
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(next - now).count() + 50;
    SetTimer(hwnd, kMinuteTimer, static_cast<UINT>(ms), nullptr);
}

class App {
public:
    App(HINSTANCE instance, UsageService& service, IEnvironment& env)
        : m_instance(instance), m_service(service), m_env(env) {}

    int run() {
        m_configPath = m_env.configDir() / L"config.json";
        if (auto cfg = loadConfig(m_configPath)) {
            m_cfg = *cfg;
        } else {
            // File cấu hình hỏng: dùng mặc định nhưng không ghi đè file của người dùng.
            m_configWritable = false;
        }

        WNDCLASSEXW wc{sizeof wc};
        wc.lpfnWndProc = &App::hostProc;
        wc.hInstance = m_instance;
        wc.lpszClassName = kHostClass;
        RegisterClassExW(&wc);
        // Cửa sổ top-level ẩn (không phải message-only) để nhận broadcast TaskbarCreated / WM_SETTINGCHANGE.
        m_host = CreateWindowExW(WS_EX_TOOLWINDOW, kHostClass, L"AIUsageMeter", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr,
                                 m_instance, this);
        if (!m_host) {
            return 1;
        }
        m_taskbarCreatedMsg = RegisterWindowMessageW(L"TaskbarCreated");

        m_widget.create(m_instance, m_cfg.widget,
                        {.onContextMenu = [this](POINT pt) { showMenu(pt); },
                         .onMoved =
                             [this](int x, int y) {
                                 m_cfg.widget.x = x;
                                 m_cfg.widget.y = y;
                                 save();
                             }});
        applyDisplay();
        armMinuteTimer(m_host);

        HWND host = m_host;
        m_service.start([host](const UsageSnapshot& snap) {
            auto* copy = new UsageSnapshot(snap);
            if (!PostMessageW(host, WM_APP_SNAPSHOT, 0, reinterpret_cast<LPARAM>(copy))) {
                delete copy;
            }
        });

        MSG msg;
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        m_service.stop();
        // Giải phóng snapshot còn nằm trong hàng đợi.
        while (PeekMessageW(&msg, nullptr, WM_APP_SNAPSHOT, WM_APP_SNAPSHOT, PM_REMOVE)) {
            delete reinterpret_cast<UsageSnapshot*>(msg.lParam);
        }
        m_tray.remove();
        return 0;
    }

private:
    HINSTANCE m_instance;
    UsageService& m_service;
    IEnvironment& m_env;
    std::filesystem::path m_configPath;
    Config m_cfg;
    bool m_configWritable = true;
    HWND m_host = nullptr;
    UINT m_taskbarCreatedMsg = 0;
    WidgetWindow m_widget;
    TrayIcon m_tray;
    TaskbarMeter m_meter;
    UsageSnapshot m_snap;
    bool m_hasSnapshot = false;
    AlertTracker m_alerts;

    void save() {
        if (m_configWritable) {
            (void)saveConfig(m_configPath, m_cfg); // lỗi ghi không làm gián đoạn app
        }
    }

    // DisplayManager: luôn có ít nhất một chỗ nhìn thấy app trên taskbar (docs/05-ui-widget.md).
    // Meter không gắn được, bị tắt, hoặc taskbar đang tự ẩn → hiện tray icon.
    bool taskbarMeterVisible() const {
        if (!m_cfg.display.taskbarMeter || !m_meter.shown()) {
            return false;
        }
        APPBARDATA abd{sizeof abd};
        return (SHAppBarMessage(ABM_GETSTATE, &abd) & ABS_AUTOHIDE) == 0;
    }

    void updateTray() {
        bool wantTray = m_cfg.display.trayIcon == TrayMode::Always || !taskbarMeterVisible();
        if (wantTray && !m_tray.added()) {
            m_tray.add(m_host, WM_APP_TRAY);
            if (m_hasSnapshot) {
                m_tray.update(m_snap, nowSeconds());
            }
        } else if (!wantTray && m_tray.added()) {
            m_tray.remove();
        }
    }

    void applyDisplay() {
        if (m_cfg.display.taskbarMeter && !m_meter.attached()) {
            if (m_meter.attach(m_instance, {.onClick = [this] { toggleWidget(); },
                                            .onContextMenu = [this](POINT pt) { showMenu(pt); },
                                            .onVisibilityChanged = [this] { updateTray(); }}) &&
                m_hasSnapshot) {
                m_meter.setSnapshot(m_snap);
            }
        } else if (!m_cfg.display.taskbarMeter && m_meter.attached()) {
            m_meter.detach();
        }
        updateTray();
        m_widget.show(m_cfg.display.desktopWidget);
    }

    void onSnapshot(std::unique_ptr<UsageSnapshot> snap) {
        m_snap = std::move(*snap);
        m_hasSnapshot = true;
        m_widget.setSnapshot(m_snap);
        m_meter.setSnapshot(m_snap);
        m_tray.update(m_snap, nowSeconds());
        for (const auto& a : m_alerts.update(m_snap)) {
            std::wstring name = widen(displayName(a.provider));
            if (a.kind == Alert::Kind::Reset) {
                m_tray.notify(name + L": quota " + widen(a.windowLabel) + L" đã reset", L"Bắt đầu window mới.");
            } else {
                m_tray.notify(name + L": đã dùng " + std::to_wstring(a.threshold) + L"% quota " + widen(a.windowLabel),
                              L"Hiện tại " + widen(percentText(UsageWindow{.usedPercent = a.usedPercent})) + L".");
            }
        }
    }

    void showMenu(POINT pt) {
        HMENU menu = CreatePopupMenu();
        auto item = [&](UINT id, const wchar_t* text, bool checked = false) {
            AppendMenuW(menu, MF_STRING | (checked ? MF_CHECKED : 0), id, text);
        };
        item(IdRefresh, L"Làm mới");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        item(IdShowWidget, L"Hiện widget", m_cfg.display.desktopWidget);
        item(IdTaskbarMeter, L"Hiện trên taskbar", m_cfg.display.taskbarMeter);
        item(IdTopmost, L"Luôn nằm trên", m_cfg.widget.alwaysOnTop);
        item(IdCompact, L"Thu gọn", m_cfg.widget.compact);
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        item(IdAutoStart, L"Khởi động cùng Windows", autoStartEnabled());
        item(IdOpenConfig, L"Mở thư mục cấu hình");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        item(IdExit, L"Thoát");

        SetForegroundWindow(m_host); // để menu đóng khi click ra ngoài
        UINT cmd = TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, pt.x, pt.y, m_host, nullptr);
        DestroyMenu(menu);
        PostMessageW(m_host, WM_NULL, 0, 0);
        onCommand(cmd);
    }

    void onCommand(UINT cmd) {
        switch (cmd) {
        case IdRefresh: m_service.requestRefresh(); break;
        case IdShowWidget:
            m_cfg.display.desktopWidget = !m_cfg.display.desktopWidget;
            applyDisplay();
            save();
            break;
        case IdTaskbarMeter:
            m_cfg.display.taskbarMeter = !m_cfg.display.taskbarMeter;
            applyDisplay();
            save();
            break;
        case IdTopmost:
            m_cfg.widget.alwaysOnTop = !m_cfg.widget.alwaysOnTop;
            m_widget.setTopmost(m_cfg.widget.alwaysOnTop);
            save();
            break;
        case IdCompact:
            m_cfg.widget.compact = !m_cfg.widget.compact;
            m_widget.setCompact(m_cfg.widget.compact);
            save();
            break;
        case IdAutoStart:
            setAutoStart(!autoStartEnabled());
            m_cfg.autoStart = autoStartEnabled();
            save();
            break;
        case IdOpenConfig: {
            std::error_code ec;
            std::filesystem::create_directories(m_configPath.parent_path(), ec);
            if (!std::filesystem::exists(m_configPath, ec)) {
                save();
            }
            ShellExecuteW(nullptr, L"open", m_configPath.parent_path().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            break;
        }
        case IdExit: DestroyWindow(m_host); break;
        default: break;
        }
    }

    void toggleWidget() {
        m_cfg.display.desktopWidget = !m_widget.visible();
        applyDisplay();
        save();
    }

    static LRESULT CALLBACK hostProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        App* self = nullptr;
        if (msg == WM_NCCREATE) {
            self = static_cast<App*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        } else {
            self = reinterpret_cast<App*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }
        if (self) {
            return self->handle(hwnd, msg, wp, lp);
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    LRESULT handle(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        if (msg == m_taskbarCreatedMsg && m_taskbarCreatedMsg != 0) {
            // Explorer khởi động lại: tray icon và meter cũ đã mất, gắn lại.
            m_tray.remove();
            m_meter.detach();
            applyDisplay();
            return 0;
        }
        switch (msg) {
        case WM_APP_SNAPSHOT: onSnapshot(std::unique_ptr<UsageSnapshot>(reinterpret_cast<UsageSnapshot*>(lp))); return 0;
        case WM_APP_TRAY:
            switch (LOWORD(lp)) {
            case NIN_SELECT:
            case NIN_KEYSELECT: toggleWidget(); break;
            case WM_CONTEXTMENU: {
                POINT pt{static_cast<short>(LOWORD(wp)), static_cast<short>(HIWORD(wp))};
                showMenu(pt);
                break;
            }
            default: break;
            }
            return 0;
        case WM_APP_SHOW:
            m_cfg.display.desktopWidget = true;
            applyDisplay();
            return 0;
        case WM_TIMER:
            if (wp == kMinuteTimer) {
                KillTimer(hwnd, kMinuteTimer);
                m_widget.invalidate();
                m_meter.refresh();
                applyDisplay(); // gắn lại meter nếu bị mất, bật/tắt tray tương ứng
                if (m_hasSnapshot) {
                    m_tray.update(m_snap, nowSeconds());
                }
                armMinuteTimer(hwnd);
            }
            return 0;
        case WM_POWERBROADCAST:
            if (wp == PBT_APMRESUMEAUTOMATIC) {
                m_service.requestRefresh(); // vừa thức dậy sau sleep
            }
            return TRUE;
        case WM_DISPLAYCHANGE:
        case WM_DPICHANGED:
            m_meter.refresh();
            applyDisplay();
            return 0;
        case WM_SETTINGCHANGE:
            m_meter.refresh(); // theme taskbar, taskbar tự ẩn…
            applyDisplay();
            if (m_hasSnapshot) {
                m_tray.update(m_snap, nowSeconds()); // theme taskbar có thể vừa đổi
            }
            return 0;
        case WM_DESTROY: PostQuitMessage(0); return 0;
        default: break;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
};

} // namespace

int runApp(HINSTANCE instance, UsageService& service, IEnvironment& env) {
    HANDLE mutex = CreateMutexW(nullptr, TRUE, kMutexName);
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (HWND other = FindWindowW(kHostClass, nullptr)) {
            PostMessageW(other, WM_APP_SHOW, 0, 0);
        }
        if (mutex) {
            CloseHandle(mutex);
        }
        return 0;
    }
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED); // WIC
    int rc = 0;
    {
        App app(instance, service, env);
        rc = app.run();
    }
    // Không gọi CoUninitialize: factory WIC/D2D là biến tĩnh, release sau đó sẽ lỗi; process thoát ngay sau đây.
    if (mutex) {
        ReleaseMutex(mutex);
        CloseHandle(mutex);
    }
    return rc;
}

} // namespace aum::ui
