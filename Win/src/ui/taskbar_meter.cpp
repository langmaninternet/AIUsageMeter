#include "ui/taskbar_meter.h"

#include "ui/format.h"
#include "ui/graphics.h"
#include "util/slot.h"

#include <UIAutomation.h>
#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <chrono>
#include <string>
#include <vector>

namespace aum::ui {

namespace {

constexpr wchar_t kClassName[] = L"AIUsageMeter.TaskbarMeter";
constexpr float kPadX = 8;     // DIP
constexpr float kDot = 7;      // colored dot diameter
constexpr float kDotGap = 6;
constexpr float kLineH = 16;
constexpr float kCellGap = 5;  // between cells of a group
constexpr float kGroupGap = 10; // between the 5h group and the week group
constexpr float kMarginRight = 10; // gap to the tray area
constexpr int kWidgetsMinWidth = 96;  // DIP reserved for the Widgets/weather button when pixels cannot be read
constexpr int kPixelThreshold = 60;  // sum of RGB differences between neighbor pixels that counts as an edge

bool taskbarIsDark() {
    DWORD value = 0;
    DWORD size = sizeof value;
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                     L"SystemUsesLightTheme", RRF_RT_REG_DWORD, nullptr, &value, &size) != ERROR_SUCCESS) {
        return true;
    }
    return value == 0;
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
    std::optional<double> percent;         // worst percent (dot color, line order)
    bool estimated = false;
};

// Detail levels, richest first; the richest one that fits the free space on the taskbar is used.
enum class Detail { Full, ShortWeekReset, NoWeekReset, Worst, WorstPercentOnly };
constexpr Detail kDetails[] = {Detail::Full, Detail::ShortWeekReset, Detail::NoWeekReset, Detail::Worst,
                               Detail::WorstPercentOnly};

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

constexpr UINT_PTR kRelayoutTimer = 1;
constexpr UINT kRelayoutDelayMs = 1000; // wait for the taskbar button add/remove animation to finish
TaskbarMeter* g_meter = nullptr;        // for the WinEvent callback (there is only one meter)

SysSeconds nowSeconds() {
    return std::chrono::time_point_cast<std::chrono::seconds>(std::chrono::system_clock::now());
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
    // use a layered popup OWNED by the taskbar: an owned window always stays above its owner in z-order and
    // is destroyed automatically when Explorer exits.
    m_hwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST, kClassName,
                             L"AIUsageMeter", WS_POPUP, 0, 0, 1, 1, m_taskbar, nullptr, instance, this);
    if (!m_hwnd) {
        m_taskbar = nullptr;
        return false;
    }
    g_meter = this;
    // Windows opening/closing change the taskbar buttons → recompute free space (debounced with a timer).
    m_hook = SetWinEventHook(EVENT_OBJECT_DESTROY, EVENT_OBJECT_HIDE, nullptr, &TaskbarMeter::winEventProc, 0, 0,
                             WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    relayout();
    return true;
}

void CALLBACK TaskbarMeter::winEventProc(HWINEVENTHOOK, DWORD, HWND hwnd, LONG idObject, LONG idChild, DWORD, DWORD) {
    if (idObject != OBJID_WINDOW || idChild != CHILDID_SELF || !g_meter || !g_meter->m_hwnd) {
        return;
    }
    if (hwnd && IsWindow(hwnd) && GetAncestor(hwnd, GA_ROOT) != hwnd) {
        return; // only top-level windows matter
    }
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
// BitBlt without CAPTUREBLT does not capture layered windows, so the meter itself is never measured.
// On failure, falls back to a fixed reserve.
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
            int last = -1;
            for (int x = 0; x + 1 < w; ++x) {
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
    if (m_hwnd) {
        KillTimer(m_hwnd, kRelayoutTimer);
    }
    if (!attached()) {
        return;
    }
    RECT tb{};
    GetWindowRect(m_taskbar, &tb);
    m_haveOccupied = queryOccupied(tb);
    render();
}

void TaskbarMeter::detach() {
    if (m_hook) {
        UnhookWinEvent(m_hook);
        m_hook = nullptr;
    }
    if (g_meter == this) {
        g_meter = nullptr;
    }
    setShown(false);
    if (m_hwnd && IsWindow(m_hwnd)) {
        DestroyWindow(m_hwnd);
    }
    m_hwnd = nullptr;
    m_taskbar = nullptr;
}

bool TaskbarMeter::attached() const {
    return m_hwnd && IsWindow(m_hwnd) && m_taskbar && IsWindow(m_taskbar) && GetWindow(m_hwnd, GW_OWNER) == m_taskbar;
}

void TaskbarMeter::setSnapshot(const UsageSnapshot& snap) {
    m_snap = snap;
    m_hasSnapshot = true;
    if (attached()) {
        render(); // text width may change; reuse measured button positions
    }
}

void TaskbarMeter::refresh() {
    relayout();
}

void TaskbarMeter::setShown(bool shown) {
    if (m_shown == shown) {
        return;
    }
    m_shown = shown;
    if (m_cb.onVisibilityChanged) {
        m_cb.onVisibilityChanged();
    }
}

void TaskbarMeter::hide() {
    if (m_hwnd) {
        ShowWindow(m_hwnd, SW_HIDE);
    }
    setShown(false);
}

void TaskbarMeter::render() {
    const UINT dpi = GetDpiForWindow(m_taskbar);
    const float scale = static_cast<float>(dpi) / 96.0f;
    // Auto-hide taskbar: the popup does not slide with it, so hide it (DisplayManager shows the tray icon).
    APPBARDATA abd{sizeof abd};
    if (SHAppBarMessage(ABM_GETSTATE, &abd) & ABS_AUTOHIDE) {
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

    ComPtr<IDWriteTextFormat> fmt;
    dwriteFactory()->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL,
                                      DWRITE_FONT_STRETCH_NORMAL, 12.0f, L"en-us", fmt.GetAddressOf());
    if (!fmt) {
        return;
    }
    fmt->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    fmt->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    auto measure = [&](const std::wstring& text) {
        if (text.empty()) {
            return 0.0f;
        }
        ComPtr<IDWriteTextLayout> layout;
        dwriteFactory()->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()), fmt.Get(), 1000, 50,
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
                lay.colW[c] = std::max(lay.colW[c], measure(cells[c]));
            }
        }
        float x = kPadX + kDot + kDotGap;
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
    // The richest detail level that fits a gap between buttons (if UIA failed, only the tray area is known).
    std::optional<int> slotX;
    Layout lay;
    int w = 0;
    for (Detail d : kDetails) {
        lay = layoutFor(d);
        w = static_cast<int>(std::ceil(lay.widthDip * scale));
        slotX = slot::findSlot(m_haveOccupied ? m_occupied : std::vector<slot::Interval>{}, static_cast<int>(tb.left),
                               static_cast<int>(tray.left), w, margin);
        if (slotX) {
            break;
        }
    }
    if (!slotX || h <= 0) {
        hide(); // no room → DisplayManager shows the tray icon
        return;
    }
    const int x = *slotX;
    const float widthDip = lay.widthDip;
    SetWindowPos(m_hwnd, HWND_TOPMOST, x, tb.top, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    setShown(true);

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
        ComPtr<ID2D1SolidColorBrush> brush;
        rt->CreateSolidColorBrush(theme.text, brush.GetAddressOf());
        rt->BeginDraw();
        // Alpha near but not 0 so the whole area takes clicks (pixels with alpha = 0 let clicks through).
        rt->Clear(D2D1::ColorF(0, 0, 0, 0.01f));
        const float total = kLineH * static_cast<float>(lines.size());
        float y = (heightDip - total) / 2;
        const D2D1_COLOR_F textColor = dark ? D2D1::ColorF(1, 1, 1, 0.95f) : D2D1::ColorF(0, 0, 0, 0.9f);
        for (const auto& l : lines) {
            float cy = y + kLineH / 2;
            D2D1_COLOR_F dot = l.percent ? levelColor(theme, *l.percent) : theme.idle;
            if (l.estimated) {
                dot.a = 0.6f;
            }
            brush->SetColor(dot);
            rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(kPadX + kDot / 2, cy), kDot / 2, kDot / 2), brush.Get());
            auto cells = cellsFor(l, lay.detail);
            for (std::size_t c = 0; c < cells.size() && c < lay.colX.size(); ++c) {
                if (cells[c].empty()) {
                    continue;
                }
                // Reset times are secondary information: dimmer than the percentages.
                bool isReset = (lay.detail == Detail::Worst && c == 2) ||
                               (lay.detail != Detail::Worst && lay.detail != Detail::WorstPercentOnly && (c == 2 || c == 4));
                D2D1_COLOR_F color = textColor;
                if (isReset) {
                    color.a *= 0.7f;
                }
                brush->SetColor(color);
                rt->DrawTextW(cells[c].c_str(), static_cast<UINT32>(cells[c].size()), fmt.Get(),
                              D2D1::RectF(lay.colX[c], y, widthDip, y + kLineH), brush.Get());
            }
            y += kLineH;
        }
        if (FAILED(rt->EndDraw())) {
            rt.Reset();
        }
    }
    if (rt) {
        SIZE size{w, h};
        POINT src{0, 0};
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        UpdateLayeredWindow(m_hwnd, screen, nullptr, &size, mem, &src, 0, &blend, ULW_ALPHA);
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
    case WM_LBUTTONUP:
        if (self->m_cb.onClick) {
            self->m_cb.onClick();
        }
        return 0;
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
        if (wp == kRelayoutTimer) {
            self->relayout();
        }
        return 0;
    case WM_NCDESTROY:
        // Explorer exiting/restarting also destroys this child window.
        if (self->m_hwnd == hwnd) {
            self->m_hwnd = nullptr;
            self->setShown(false);
        }
        break;
    default: break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace aum::ui
