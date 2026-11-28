#include "ui/taskbar_meter.h"

#include "ui/format.h"
#include "ui/graphics.h"
#include "util/slot.h"

#include <CommCtrl.h>
#include <UIAutomation.h>
#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <numbers>
#include <string>
#include <vector>

namespace aum::ui {

namespace {

constexpr wchar_t kClassName[] = L"AIUsageMeter.TaskbarMeter";
constexpr float kPadX = 8;          // DIP
constexpr float kRing = 11;         // diameter of the per-line usage ring
constexpr float kRingStroke = 1.75f;
constexpr float kRingGap = 7;
constexpr float kLineH = 16;
constexpr float kCellGap = 5;       // between cells of a group
constexpr float kGroupGap = 10;     // between the 5h group and the week group
constexpr float kMarginRight = 10;  // gap to neighboring taskbar content
constexpr float kButtonH = 40;      // height of a Windows 11 taskbar button (hover plate)
constexpr float kFontSize = 12;     // same size as the taskbar clock
constexpr int kWidgetsMinWidth = 96; // DIP reserved for the Widgets/weather button when pixels cannot be read
constexpr int kPixelThreshold = 60;  // sum of RGB differences between neighbor pixels that counts as an edge
constexpr UINT WM_APP_APPBAR = WM_APP + 10;

constexpr UINT_PTR kRelayoutTimer = 1;     // after the taskbar button add/remove animation has finished
constexpr UINT_PTR kRelayoutFastTimer = 2; // early pass so buttons do not sit on top of the meter for long
constexpr UINT kRelayoutDelayMs = 1000;
constexpr UINT kRelayoutFastDelayMs = 250;
TaskbarMeter* g_meter = nullptr; // for the WinEvent callback (there is only one meter)

bool taskbarIsDark() {
    DWORD value = 0;
    DWORD size = sizeof value;
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                     L"SystemUsesLightTheme", RRF_RT_REG_DWORD, nullptr, &value, &size) != ERROR_SUCCESS) {
        return true;
    }
    return value == 0;
}

// The taskbar's own font: Segoe UI Variable on Windows 11, Segoe UI on older systems.
const wchar_t* taskbarFont() {
    static const wchar_t* font = [] {
        ComPtr<IDWriteFontCollection> fonts;
        UINT32 index = 0;
        BOOL exists = FALSE;
        if (SUCCEEDED(dwriteFactory()->GetSystemFontCollection(fonts.GetAddressOf())) && fonts) {
            fonts->FindFamilyName(L"Segoe UI Variable Text", &index, &exists);
        }
        return exists ? L"Segoe UI Variable Text" : L"Segoe UI";
    }();
    return font;
}

// A full-screen app (game, video, presentation) is in front: the taskbar is covered, so the meter must not be.
bool fullscreenAppRunning() {
    QUERY_USER_NOTIFICATION_STATE state{};
    if (FAILED(SHQueryUserNotificationState(&state))) {
        return false;
    }
    return state == QUNS_BUSY || state == QUNS_RUNNING_D3D_FULL_SCREEN || state == QUNS_PRESENTATION_MODE;
}

wchar_t letterFor(ProviderId id) {
    switch (id) {
    case ProviderId::Claude: return L'C';
    case ProviderId::Codex: return L'X';
    }
    return L'?';
}

// One provider per line, split into cells so columns line up across the two lines.
struct Line {
    std::wstring letter;
    std::wstring sessionPct, sessionReset; // "5h 42%", "1:12"
    std::wstring weekPct, weekReset;       // "Wk 35%", "Mon 14:00"
    std::wstring weekDay;                  // "Mon" (or the countdown when < 24h)
    std::wstring worstPct, worstReset;     // the window closest to its limit: "42%", "1:12"
    std::optional<double> percent;         // worst percent (ring, line order)
    bool estimated = false;
};

// Detail levels, richest first; the richest one that fits the free space on the taskbar is used.
enum class Detail { Full, ShortWeekReset, NoWeekReset, Worst, WorstPercentOnly };
constexpr Detail kDetails[] = {Detail::Full, Detail::ShortWeekReset, Detail::NoWeekReset, Detail::Worst,
                               Detail::WorstPercentOnly};
constexpr int kDetailCount = static_cast<int>(std::size(kDetails));

std::vector<std::wstring> cellsFor(const Line& l, Detail d) {
    switch (d) {
    case Detail::Full: return {l.letter, l.sessionPct, l.sessionReset, l.weekPct, l.weekReset};
    case Detail::ShortWeekReset: return {l.letter, l.sessionPct, l.sessionReset, l.weekPct, l.weekDay};
    case Detail::NoWeekReset: return {l.letter, l.sessionPct, l.sessionReset, l.weekPct};
    case Detail::Worst: return {l.letter, l.worstPct, l.worstReset};
    case Detail::WorstPercentOnly: return {l.letter, l.worstPct};
    }
    return {l.letter};
}

bool isResetCell(Detail d, std::size_t c) {
    switch (d) {
    case Detail::Worst: return c == 2;
    case Detail::WorstPercentOnly: return false;
    default: return c == 2 || c == 4;
    }
}

std::wstring resetText(const UsageWindow& w, SysSeconds now) {
    if (!w.resetsAt) {
        return {};
    }
    return widen(*w.resetsAt - now <= std::chrono::hours(24) ? countdown(*w.resetsAt, now) : localTime(*w.resetsAt, now));
}

std::vector<Line> buildLines(const UsageSnapshot& snap, SysSeconds now) {
    std::vector<Line> lines;
    for (const auto& p : snap.providers) {
        if (!p.installed) {
            continue;
        }
        Line l;
        l.letter = std::wstring(1, letterFor(p.id));
        const UsageWindow* session = nullptr;
        const UsageWindow* week = nullptr;
        for (const auto& w : p.windows) {
            if (!session && w.kind == WindowKind::Session5h) {
                session = &w;
            }
            if (!week && w.kind == WindowKind::Weekly) {
                week = &w;
            }
        }
        if (session) {
            l.sessionPct = widen(session->label) + L" " + widen(percentText(*session));
            l.sessionReset = resetText(*session, now);
        }
        if (week) {
            l.weekPct = L"Wk " + widen(percentText(*week));
            l.weekReset = resetText(*week, now);
            l.weekDay = l.weekReset.substr(0, l.weekReset.find(L' ')); // "Mon 14:00" → "Mon"; "1:12" stays
        }
        if (const UsageWindow* w = mostConstrained(p)) {
            l.worstPct = widen(percentText(*w));
            if (w->resetsAt && *w->resetsAt - now <= std::chrono::hours(24)) {
                l.worstReset = widen(countdown(*w->resetsAt, now));
            }
            l.percent = w->usedPercent;
            l.estimated = w->confidence == Confidence::Estimated;
        } else {
            l.worstPct = L"—";
        }
        if (!session && !week) { // no 5h/week windows: the full levels fall back to the worst window
            l.sessionPct = l.worstPct;
            l.sessionReset = l.worstReset;
        }
        lines.push_back(std::move(l));
    }
    // Prefer the provider closest to its limit when there is room for only one line.
    std::stable_sort(lines.begin(), lines.end(),
                     [](const Line& a, const Line& b) { return a.percent.value_or(-1) > b.percent.value_or(-1); });
    return lines;
}

SysSeconds nowSeconds() {
    return std::chrono::time_point_cast<std::chrono::seconds>(std::chrono::system_clock::now());
}

// Small usage ring (like the tray icon): faint full track + arc for the used share, clockwise from 12 o'clock.
void drawRing(ID2D1RenderTarget* rt, ID2D1SolidColorBrush* brush, D2D1_POINT_2F c, float r,
              std::optional<double> percent, D2D1_COLOR_F track, D2D1_COLOR_F fill) {
    brush->SetColor(track);
    rt->DrawEllipse(D2D1::Ellipse(c, r, r), brush, kRingStroke);
    if (!percent || *percent <= 0) {
        return;
    }
    brush->SetColor(fill);
    const double p = std::min(*percent, 100.0);
    if (p >= 99.5) {
        rt->DrawEllipse(D2D1::Ellipse(c, r, r), brush, kRingStroke);
        return;
    }
    const double angle = p / 100.0 * 2 * std::numbers::pi;
    D2D1_POINT_2F start{c.x, c.y - r};
    D2D1_POINT_2F end{c.x + r * static_cast<float>(std::sin(angle)), c.y - r * static_cast<float>(std::cos(angle))};
    ComPtr<ID2D1PathGeometry> path;
    ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(d2dFactory()->CreatePathGeometry(path.GetAddressOf())) || FAILED(path->Open(sink.GetAddressOf()))) {
        return;
    }
    sink->BeginFigure(start, D2D1_FIGURE_BEGIN_HOLLOW);
    sink->AddArc(D2D1::ArcSegment(end, D2D1::SizeF(r, r), 0, D2D1_SWEEP_DIRECTION_CLOCKWISE,
                                  p > 50 ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL));
    sink->EndFigure(D2D1_FIGURE_END_OPEN);
    if (SUCCEEDED(sink->Close())) {
        ComPtr<ID2D1StrokeStyle> style;
        d2dFactory()->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND),
                                        nullptr, 0, style.GetAddressOf());
        rt->DrawGeometry(path.Get(), brush, kRingStroke, style.Get());
    }
}

} // namespace

TaskbarMeter::~TaskbarMeter() {
    detach();
}

bool TaskbarMeter::attach(HINSTANCE instance, Callbacks cb) {
    detach();
    m_cb = std::move(cb);
    m_taskbar = FindWindowW(L"Shell_TrayWnd", nullptr);
    if (!m_taskbar) {
        return false;
    }
    RECT tb{};
    GetWindowRect(m_taskbar, &tb);
    if (tb.right - tb.left < tb.bottom - tb.top) {
        return false; // vertical taskbar (Windows 10): not supported yet
    }
    if (!FindWindowExW(m_taskbar, nullptr, L"TrayNotifyWnd", nullptr)) {
        return false; // Explorer's window structure has changed
    }

    WNDCLASSEXW wc{sizeof wc};
    wc.lpfnWndProc = &TaskbarMeter::wndProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kClassName;
    RegisterClassExW(&wc);

    // Windows 11: the taskbar's XAML layer (DirectComposition) draws over every CHILD window of Shell_TrayWnd, so
    // use a layered popup OWNED by the taskbar: an owned window stays just above its owner in z-order (it follows
    // the taskbar instead of floating over everything) and is destroyed automatically when Explorer exits.
    m_hwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST, kClassName,
                             L"AIUsageMeter", WS_POPUP, 0, 0, 1, 1, m_taskbar, nullptr, instance, this);
    if (!m_hwnd) {
        m_taskbar = nullptr;
        return false;
    }
    g_meter = this;

    // An appbar with no reserved area: Explorer then tells us when a full-screen app opens/closes and when the
    // taskbar's auto-hide state or position changes.
    APPBARDATA abd{sizeof abd};
    abd.hWnd = m_hwnd;
    abd.uCallbackMessage = WM_APP_APPBAR;
    m_appBar = SHAppBarMessage(ABM_NEW, &abd) != FALSE;

    // Tooltip with the same details as the tray icon.
    INITCOMMONCONTROLSEX icc{sizeof icc, ICC_WIN95_CLASSES};
    InitCommonControlsEx(&icc);
    m_tooltip = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, TOOLTIPS_CLASSW, nullptr,
                                WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                                CW_USEDEFAULT, m_hwnd, nullptr, instance, nullptr);
    if (m_tooltip) {
        m_tipText = L"AIUsageMeter";
        TTTOOLINFOW ti{sizeof ti};
        ti.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
        ti.hwnd = m_hwnd;
        ti.uId = reinterpret_cast<UINT_PTR>(m_hwnd);
        ti.lpszText = m_tipText.data();
        SendMessageW(m_tooltip, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&ti));
        SendMessageW(m_tooltip, TTM_SETMAXTIPWIDTH, 0, 600); // enables multi-line text
    }

    // Windows opening/closing change the taskbar buttons → recompute free space (debounced with timers).
    m_hook = SetWinEventHook(EVENT_OBJECT_DESTROY, EVENT_OBJECT_HIDE, nullptr, &TaskbarMeter::winEventProc, 0, 0,
                             WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    // Explorer re-raises the taskbar when the foreground window changes (and when it is clicked); on recent
    // Windows 11 builds that lifts it over its owned windows too, so put the meter back on top each time.
    m_foregroundHook = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr,
                                       &TaskbarMeter::foregroundProc, 0, 0,
                                       WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    if (m_hasSnapshot) {
        updateTooltip();
    }
    relayout();
    // Registering the appbar makes Explorer re-arrange the taskbar shortly after: lay out again once it settles.
    SetTimer(m_hwnd, kRelayoutTimer, kRelayoutDelayMs, nullptr);
    return true;
}

void CALLBACK TaskbarMeter::foregroundProc(HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD) {
    if (g_meter) {
        g_meter->raise();
    }
}

void TaskbarMeter::raise() {
    if (m_shown && m_hwnd && IsWindowVisible(m_hwnd)) {
        if (fullscreenAppRunning()) { // ABN_FULLSCREENAPP may arrive after the foreground change
            hide();                   // the next relayout (ABN or the minute timer) shows it again
            return;
        }
        SetWindowPos(m_hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
}

void CALLBACK TaskbarMeter::winEventProc(HWINEVENTHOOK, DWORD, HWND hwnd, LONG idObject, LONG idChild, DWORD, DWORD) {
    if (idObject != OBJID_WINDOW || idChild != CHILDID_SELF || !g_meter || !g_meter->m_hwnd) {
        return;
    }
    if (hwnd && IsWindow(hwnd) && GetAncestor(hwnd, GA_ROOT) != hwnd) {
        return; // only top-level windows matter
    }
    SetTimer(g_meter->m_hwnd, kRelayoutFastTimer, kRelayoutFastDelayMs, nullptr);
    SetTimer(g_meter->m_hwnd, kRelayoutTimer, kRelayoutDelayMs, nullptr);
}

// Actual positions of the taskbar buttons (Widgets, Start, Search, apps…) via UI Automation.
// On Windows 11, the ReBarWindow32/MSTaskSwWClass rects do not reflect the XAML-drawn button area.
bool TaskbarMeter::queryOccupied(const RECT& taskbar) {
    if (!m_uia && FAILED(CoCreateInstance(__uuidof(CUIAutomation), nullptr, CLSCTX_INPROC_SERVER,
                                          IID_PPV_ARGS(m_uia.GetAddressOf())))) {
        return false;
    }
    ComPtr<IUIAutomationElement> root;
    if (FAILED(m_uia->ElementFromHandle(m_taskbar, root.GetAddressOf())) || !root) {
        return false;
    }
    VARIANT vButton{}, vEdit{};
    vButton.vt = vEdit.vt = VT_I4;
    vButton.lVal = UIA_ButtonControlTypeId;
    vEdit.lVal = UIA_EditControlTypeId;
    ComPtr<IUIAutomationCondition> cButton, cEdit, cond;
    m_uia->CreatePropertyCondition(UIA_ControlTypePropertyId, vButton, cButton.GetAddressOf());
    m_uia->CreatePropertyCondition(UIA_ControlTypePropertyId, vEdit, cEdit.GetAddressOf());
    if (!cButton || !cEdit || FAILED(m_uia->CreateOrCondition(cButton.Get(), cEdit.Get(), cond.GetAddressOf()))) {
        return false;
    }
    ComPtr<IUIAutomationElementArray> found;
    if (FAILED(root->FindAll(TreeScope_Descendants, cond.Get(), found.GetAddressOf())) || !found) {
        return false;
    }
    int n = 0;
    found->get_Length(&n);
    const int tbWidth = taskbar.right - taskbar.left;
    m_occupied.clear();
    std::optional<RECT> widgets;
    for (int i = 0; i < n; ++i) {
        ComPtr<IUIAutomationElement> e;
        RECT r{};
        if (FAILED(found->GetElement(i, e.GetAddressOf())) || FAILED(e->get_CurrentBoundingRectangle(&r))) {
            continue;
        }
        BSTR automationId = nullptr;
        if (SUCCEEDED(e->get_CurrentAutomationId(&automationId)) && automationId) {
            if (wcscmp(automationId, L"WidgetsButton") == 0) {
                widgets = r;
            }
            SysFreeString(automationId);
        }
        // Skip elements that are empty, outside the taskbar, or cover almost all of it (containers).
        if (r.right <= r.left || r.bottom <= taskbar.top || r.top >= taskbar.bottom ||
            r.right - r.left > tbWidth / 2) {
            continue;
        }
        m_occupied.push_back({r.left, r.right});
    }
    // The weather text next to the Widgets button is drawn outside its UIA rect: measure it from the pixels.
    if (widgets) {
        int scanRight = static_cast<int>(taskbar.right);
        if (HWND trayWnd = FindWindowExW(m_taskbar, nullptr, L"TrayNotifyWnd", nullptr)) {
            RECT tray{};
            GetWindowRect(trayWnd, &tray);
            scanRight = std::min(scanRight, static_cast<int>(tray.left));
        }
        for (const auto& iv : m_occupied) {
            if (iv.left >= widgets->right) {
                scanRight = std::min(scanRight, iv.left);
            }
        }
        int contentRight = measureContentRight(*widgets, scanRight, taskbar);
        m_occupied.push_back({static_cast<int>(widgets->left), contentRight});
    }
    return true;
}

// Rightmost column between the Widgets button and `scanRight` whose pixels differ from the taskbar background.
// The capture DOES include the meter itself (with DWM, layered windows are captured even without CAPTUREBLT),
// so the meter's own columns are skipped; otherwise it would see itself, decide there is no room, hide, then find
// room again on the next pass, and so on. On failure, falls back to a fixed reserve.
int TaskbarMeter::measureContentRight(const RECT& widgets, int scanRight, const RECT& taskbar) {
    const int fallback = std::max<int>(widgets.right,
                                       widgets.left + MulDiv(kWidgetsMinWidth, static_cast<int>(GetDpiForWindow(m_taskbar)), 96));
    const int left = widgets.right;
    const int w = scanRight - left;
    const int h = taskbar.bottom - taskbar.top;
    if (w < 16 || h <= 0) {
        return std::min(fallback, std::max(left, scanRight));
    }
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    HDC screen = GetDC(nullptr);
    HDC mem = CreateCompatibleDC(screen);
    void* bits = nullptr;
    HBITMAP dib = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    int result = fallback;
    if (dib) {
        HGDIOBJ old = SelectObject(mem, dib);
        if (BitBlt(mem, 0, 0, w, h, screen, left, taskbar.top, SRCCOPY)) {
            const auto* px = static_cast<const std::uint32_t*>(bits);
            auto diff = [](std::uint32_t a, std::uint32_t b) {
                int d = 0;
                for (int shift = 0; shift < 24; shift += 8) {
                    d += std::abs(static_cast<int>((a >> shift) & 0xFF) - static_cast<int>((b >> shift) & 0xFF));
                }
                return d;
            };
            // Local contrast: the Mica background changes smoothly, text and icons have sharp edges.
            const int y0 = h / 6, y1 = h - h / 6; // skip the taskbar's top border and bottom indicators
            int selfLeft = w, selfRight = w; // the meter's own columns, in capture coordinates
            if (m_hwnd && IsWindowVisible(m_hwnd)) {
                RECT self{};
                GetWindowRect(m_hwnd, &self);
                selfLeft = static_cast<int>(self.left) - left - 1;
                selfRight = static_cast<int>(self.right) - left + 1;
            }
            int last = -1;
            for (int x = 0; x + 1 < w; ++x) {
                if (x >= selfLeft && x < selfRight) {
                    continue;
                }
                for (int y = y0; y + 1 < y1; ++y) {
                    std::uint32_t c = px[y * w + x];
                    if (diff(c, px[y * w + x + 1]) > kPixelThreshold || diff(c, px[(y + 1) * w + x]) > kPixelThreshold) {
                        last = x + 1;
                        break;
                    }
                }
            }
            result = last < 0 ? static_cast<int>(widgets.right) : left + last + 1;
        }
        SelectObject(mem, old);
        DeleteObject(dib);
    }
    DeleteDC(mem);
    ReleaseDC(nullptr, screen);
    return result;
}

void TaskbarMeter::relayout() {
    if (!attached()) {
        return;
    }
    RECT tb{};
    GetWindowRect(m_taskbar, &tb);
    m_haveOccupied = queryOccupied(tb);
    render();
}

void TaskbarMeter::unregisterAppBar() {
    if (m_appBar && m_hwnd) {
        APPBARDATA abd{sizeof abd};
        abd.hWnd = m_hwnd;
        SHAppBarMessage(ABM_REMOVE, &abd);
    }
    m_appBar = false;
}

void TaskbarMeter::detach() {
    for (HWINEVENTHOOK* hook : {&m_hook, &m_foregroundHook}) {
        if (*hook) {
            UnhookWinEvent(*hook);
            *hook = nullptr;
        }
    }
    if (g_meter == this) {
        g_meter = nullptr;
    }
    m_shown = false;
    m_center.reset();
    if (m_hwnd && IsWindow(m_hwnd)) {
        unregisterAppBar();
        DestroyWindow(m_hwnd); // also destroys the owned tooltip
    }
    m_hwnd = nullptr;
    m_tooltip = nullptr;
    m_taskbar = nullptr;
    m_appBar = false;
    m_hover = m_pressed = false;
}

bool TaskbarMeter::attached() const {
    return m_hwnd && IsWindow(m_hwnd) && m_taskbar && IsWindow(m_taskbar) && GetWindow(m_hwnd, GW_OWNER) == m_taskbar;
}

void TaskbarMeter::setSnapshot(const UsageSnapshot& snap) {
    m_snap = snap;
    m_hasSnapshot = true;
    if (attached()) {
        updateTooltip();
        render(); // text width may change; reuse measured button positions
    }
}

void TaskbarMeter::refresh() {
    if (attached()) {
        updateTooltip(); // countdowns in the text
    }
    relayout();
}

void TaskbarMeter::updateTooltip() {
    if (!m_tooltip) {
        return;
    }
    std::wstring text = m_hasSnapshot ? usageSummary(m_snap, nowSeconds()) : std::wstring(L"AIUsageMeter");
    if (text == m_tipText) {
        return;
    }
    m_tipText = std::move(text);
    TTTOOLINFOW ti{sizeof ti};
    ti.hwnd = m_hwnd;
    ti.uId = reinterpret_cast<UINT_PTR>(m_hwnd);
    ti.lpszText = m_tipText.data();
    SendMessageW(m_tooltip, TTM_UPDATETIPTEXTW, 0, reinterpret_cast<LPARAM>(&ti));
}

void TaskbarMeter::hide() {
    if (m_hwnd) {
        ShowWindow(m_hwnd, SW_HIDE);
    }
    m_shown = false;
    m_hover = m_pressed = false;
}

void TaskbarMeter::render() {
    if (!attached()) {
        return;
    }
    const UINT dpi = GetDpiForWindow(m_taskbar);
    const float scale = static_cast<float>(dpi) / 96.0f;
    // Auto-hide taskbar: the popup cannot slide with it, so hide it (the tray icon is always there).
    // Full-screen app or hidden taskbar: the taskbar is not visible, so neither is the meter.
    APPBARDATA abd{sizeof abd};
    if ((SHAppBarMessage(ABM_GETSTATE, &abd) & ABS_AUTOHIDE) || m_fullscreen || fullscreenAppRunning() || !IsWindowVisible(m_taskbar)) {
        hide();
        return;
    }
    RECT tb{}, tray{};
    GetWindowRect(m_taskbar, &tb);
    HWND trayWnd = FindWindowExW(m_taskbar, nullptr, L"TrayNotifyWnd", nullptr);
    if (!trayWnd) {
        hide();
        return;
    }
    GetWindowRect(trayWnd, &tray); // screen coordinates

    const float heightDip = static_cast<float>(tb.bottom - tb.top) / scale;
    const int maxLines = heightDip >= 2 * kLineH + 8 ? 2 : 1;
    auto lines = m_hasSnapshot ? buildLines(m_snap, nowSeconds()) : std::vector<Line>{};
    if (lines.empty()) {
        Line placeholder;
        placeholder.letter = m_hasSnapshot ? L"—" : L"…";
        lines.push_back(placeholder);
    }
    if (static_cast<int>(lines.size()) > maxLines) {
        lines.resize(static_cast<std::size_t>(maxLines));
    }

    ComPtr<IDWriteTextFormat> fmt, fmtBold;
    dwriteFactory()->CreateTextFormat(taskbarFont(), nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                                      DWRITE_FONT_STRETCH_NORMAL, kFontSize, L"en-us", fmt.GetAddressOf());
    dwriteFactory()->CreateTextFormat(taskbarFont(), nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL,
                                      DWRITE_FONT_STRETCH_NORMAL, kFontSize, L"en-us", fmtBold.GetAddressOf());
    if (!fmt || !fmtBold) {
        return;
    }
    for (auto* f : {fmt.Get(), fmtBold.Get()}) {
        f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    }
    auto formatFor = [&](std::size_t col) { return col == 0 ? fmtBold.Get() : fmt.Get(); }; // provider letter: bold
    auto measure = [&](const std::wstring& text, IDWriteTextFormat* f) {
        if (text.empty()) {
            return 0.0f;
        }
        ComPtr<IDWriteTextLayout> layout;
        dwriteFactory()->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()), f, 1000, 50,
                                          layout.GetAddressOf());
        DWRITE_TEXT_METRICS m{};
        if (layout) {
            layout->GetMetrics(&m);
        }
        return std::ceil(m.widthIncludingTrailingWhitespace);
    };

    // Column layout for a detail level: width of each column (max over lines) and its x offset.
    struct Layout {
        Detail detail = Detail::Full;
        std::vector<float> colX, colW;
        float widthDip = 0;
    };
    auto layoutFor = [&](Detail d) {
        Layout lay;
        lay.detail = d;
        for (const auto& l : lines) {
            auto cells = cellsFor(l, d);
            if (lay.colW.size() < cells.size()) {
                lay.colW.resize(cells.size(), 0);
            }
            for (std::size_t c = 0; c < cells.size(); ++c) {
                lay.colW[c] = std::max(lay.colW[c], measure(cells[c], formatFor(c)));
            }
        }
        float x = kPadX + kRing + kRingGap;
        for (std::size_t c = 0; c < lay.colW.size(); ++c) {
            lay.colX.push_back(x);
            if (lay.colW[c] > 0) {
                // Wider gap between the 5h group and the week group (column 3 starts the week group).
                float gap = (c + 1 == 3) ? kGroupGap : kCellGap;
                x += lay.colW[c] + (c + 1 < lay.colW.size() ? gap : 0);
            }
        }
        lay.widthDip = x + kPadX;
        return lay;
    };

    const int h = tb.bottom - tb.top;
    const int margin = static_cast<int>(kMarginRight * scale);
    const auto occupied = m_haveOccupied ? m_occupied : std::vector<slot::Interval>{};
    // The richest detail level that fits a gap between buttons (if UIA failed, only the tray area is known).
    struct Choice {
        int index = kDetailCount; // kDetailCount = nothing fits
        int x = 0;
        int w = 0;
        Layout lay;
    };
    auto best = [&](std::optional<int> stickTo) {
        Choice c;
        for (int i = 0; i < kDetailCount; ++i) {
            Layout lay = layoutFor(kDetails[i]);
            int w = static_cast<int>(std::ceil(lay.widthDip * scale));
            if (auto x = slot::findSlot(occupied, static_cast<int>(tb.left), static_cast<int>(tray.left), w, margin,
                                        stickTo)) {
                return Choice{i, *x, w, std::move(lay)};
            }
        }
        return c;
    };
    // Stay in the current gap; move to another gap only when that shows more detail. This keeps the meter from
    // jumping back and forth as windows open and close.
    Choice choice = best(std::nullopt);
    if (m_shown && m_center) {
        Choice here = best(m_center);
        if (here.index <= choice.index) {
            choice = std::move(here);
        }
    }
    if (choice.index >= kDetailCount || h <= 0) {
        hide(); // no room (the tray icon is always there)
        return;
    }
    const int x = choice.x;
    const int w = choice.w;
    const Layout& lay = choice.lay;
    const float widthDip = lay.widthDip;
    m_detailIndex = choice.index;
    m_center = x + w / 2;
    // Draw into a premultiplied 32bpp DIB, then UpdateLayeredWindow (per-pixel alpha).
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    HDC screen = GetDC(nullptr);
    HDC mem = CreateCompatibleDC(screen);
    void* bits = nullptr;
    HBITMAP dib = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ old = SelectObject(mem, dib);

    auto props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
                                              D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
                                              static_cast<float>(dpi), static_cast<float>(dpi));
    ComPtr<ID2D1DCRenderTarget> rt;
    if (dib && SUCCEEDED(d2dFactory()->CreateDCRenderTarget(&props, rt.GetAddressOf()))) {
        RECT rc{0, 0, w, h};
        rt->BindDC(mem, &rc);
        rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        const bool dark = taskbarIsDark();
        const Theme theme = makeTheme(dark);
        // Windows 11 taskbar text colors (TextFillColorPrimary / Secondary).
        const D2D1_COLOR_F primary = dark ? D2D1::ColorF(1, 1, 1, 1.0f) : D2D1::ColorF(0, 0, 0, 0.894f);
        const D2D1_COLOR_F secondary = dark ? D2D1::ColorF(1, 1, 1, 0.786f) : D2D1::ColorF(0, 0, 0, 0.62f);
        ComPtr<ID2D1SolidColorBrush> brush;
        rt->CreateSolidColorBrush(primary, brush.GetAddressOf());
        rt->BeginDraw();
        // Alpha near but not 0 so the whole area takes clicks (pixels with alpha = 0 let clicks through).
        rt->Clear(D2D1::ColorF(0, 0, 0, 0.01f));
        if (m_hover || m_pressed) {
            // Same rounded plate as the taskbar buttons on hover/press.
            const float inset = std::max(2.0f, (heightDip - kButtonH) / 2);
            const auto plate = D2D1::RoundedRect(D2D1::RectF(0.5f, inset + 0.5f, widthDip - 0.5f, heightDip - inset - 0.5f),
                                                 4, 4);
            D2D1_COLOR_F fill = dark ? D2D1::ColorF(1, 1, 1, m_pressed ? 0.045f : 0.075f)
                                     : D2D1::ColorF(1, 1, 1, m_pressed ? 0.45f : 0.7f);
            D2D1_COLOR_F edge = dark ? D2D1::ColorF(1, 1, 1, 0.05f) : D2D1::ColorF(0, 0, 0, 0.06f);
            brush->SetColor(fill);
            rt->FillRoundedRectangle(plate, brush.Get());
            brush->SetColor(edge);
            rt->DrawRoundedRectangle(plate, brush.Get(), 1.0f);
        }
        const float total = kLineH * static_cast<float>(lines.size());
        float y = (heightDip - total) / 2;
        D2D1_COLOR_F track = primary;
        track.a = dark ? 0.22f : 0.18f;
        for (const auto& l : lines) {
            const float cy = y + kLineH / 2;
            D2D1_COLOR_F level = l.percent ? levelColor(theme, *l.percent) : theme.idle;
            if (l.estimated) {
                level.a = 0.6f;
            }
            drawRing(rt.Get(), brush.Get(), D2D1::Point2F(kPadX + kRing / 2, cy), kRing / 2 - kRingStroke / 2,
                     l.percent, track, level);
            auto cells = cellsFor(l, lay.detail);
            for (std::size_t c = 0; c < cells.size() && c < lay.colX.size(); ++c) {
                if (cells[c].empty()) {
                    continue;
                }
                // Reset times are secondary information.
                brush->SetColor(isResetCell(lay.detail, c) ? secondary : primary);
                rt->DrawTextW(cells[c].c_str(), static_cast<UINT32>(cells[c].size()), formatFor(c),
                              D2D1::RectF(lay.colX[c], y, widthDip, y + kLineH), brush.Get());
            }
            y += kLineH;
        }
        if (FAILED(rt->EndDraw())) {
            rt.Reset();
        }
    }
    // Position, size and content change in one UpdateLayeredWindow call, and the window is shown only after it
    // has content. Showing a layered window before its first update leaves it invisible until it is moved again,
    // which is why the meter used to appear and disappear seemingly at random.
    if (rt) {
        SIZE size{w, h};
        POINT src{0, 0};
        POINT dst{x, static_cast<int>(tb.top)};
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        if (UpdateLayeredWindow(m_hwnd, screen, &dst, &size, mem, &src, 0, &blend, ULW_ALPHA)) {
            // Topmost band, owned by the taskbar: above the taskbar, still below Start and the system flyouts.
            // Re-asserted on every draw because Explorer can raise the taskbar over it (see foregroundProc).
            SetWindowPos(m_hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
            m_shown = true;
        }
    }
    SelectObject(mem, old);
    if (dib) {
        DeleteObject(dib);
    }
    DeleteDC(mem);
    ReleaseDC(nullptr, screen);
}

LRESULT CALLBACK TaskbarMeter::wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    TaskbarMeter* self = nullptr;
    if (msg == WM_NCCREATE) {
        self = static_cast<TaskbarMeter*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<TaskbarMeter*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (!self) {
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
    switch (msg) {
    case WM_MOUSEMOVE:
        if (!self->m_hover) {
            self->m_hover = true;
            TRACKMOUSEEVENT tme{sizeof tme, TME_LEAVE, hwnd, 0};
            TrackMouseEvent(&tme);
            self->render();
        }
        return 0;
    case WM_MOUSELEAVE:
        self->m_hover = false;
        self->m_pressed = false;
        self->render();
        return 0;
    case WM_LBUTTONDOWN:
        self->m_pressed = true;
        self->render();
        return 0;
    case WM_LBUTTONUP: {
        const bool click = self->m_pressed;
        self->m_pressed = false;
        self->render();
        if (click && self->m_cb.onClick) {
            self->m_cb.onClick();
        }
        return 0;
    }
    case WM_RBUTTONUP: {
        POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        ClientToScreen(hwnd, &pt);
        if (self->m_cb.onContextMenu) {
            self->m_cb.onContextMenu(pt);
        }
        return 0;
    }
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_TIMER:
        if (wp == kRelayoutTimer || wp == kRelayoutFastTimer) {
            KillTimer(hwnd, wp);
            self->relayout();
        }
        return 0;
    case WM_APP_APPBAR:
        switch (wp) {
        case ABN_FULLSCREENAPP:
            self->m_fullscreen = lp != 0;
            self->render();
            break;
        case ABN_STATECHANGE: // auto-hide toggled
        case ABN_POSCHANGED:  // taskbar moved/resized
            SetTimer(hwnd, kRelayoutFastTimer, kRelayoutFastDelayMs, nullptr);
            break;
        default: break;
        }
        return 0;
    case WM_NCDESTROY:
        // Explorer exiting/restarting destroys this owned window too.
        if (self->m_hwnd == hwnd) {
            self->unregisterAppBar();
            self->m_hwnd = nullptr;
            self->m_tooltip = nullptr;
            self->m_shown = false;
            self->m_center.reset();
        }
        break;
    default: break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace aum::ui
