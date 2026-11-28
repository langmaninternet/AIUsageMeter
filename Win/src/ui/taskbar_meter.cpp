#include "ui/taskbar_meter.h"

#include "ui/format.h"
#include "ui/graphics.h"
#include "util/slot.h"

#include <UIAutomation.h>
#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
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
constexpr float kMarginRight = 10; // gap to the tray area
constexpr int kWidgetsMinWidth = 96;  // DIP reserved for the Widgets/weather button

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

struct Line {
    std::wstring text;
    std::optional<double> percent;
    bool estimated = false;
};

std::vector<Line> buildLines(const UsageSnapshot& snap, SysSeconds now) {
    std::vector<Line> lines;
    for (const auto& p : snap.providers) {
        if (!p.installed) {
            continue;
        }
        Line l;
        const UsageWindow* w = mostConstrained(p);
        std::wstring s(1, letterFor(p.id));
        if (w) {
            s += L" " + widen(percentText(*w));
            if (w->resetsAt && *w->resetsAt - now <= std::chrono::hours(24)) {
                s += L" · " + widen(countdown(*w->resetsAt, now));
            }
            l.percent = w->usedPercent;
            l.estimated = w->confidence == Confidence::Estimated;
        } else {
            s += L" —";
        }
        l.text = std::move(s);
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
    const int widgetsMin = MulDiv(kWidgetsMinWidth, static_cast<int>(GetDpiForWindow(m_taskbar)), 96);
    for (int i = 0; i < n; ++i) {
        ComPtr<IUIAutomationElement> e;
        RECT r{};
        if (FAILED(found->GetElement(i, e.GetAddressOf())) || FAILED(e->get_CurrentBoundingRectangle(&r))) {
            continue;
        }
        // The weather text next to the Widgets button is not in its UIA rect: reserve a minimum width.
        BSTR automationId = nullptr;
        if (SUCCEEDED(e->get_CurrentAutomationId(&automationId)) && automationId) {
            if (wcscmp(automationId, L"WidgetsButton") == 0) {
                r.right = std::max<LONG>(r.right, r.left + widgetsMin);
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
    return true;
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
    auto lines = m_hasSnapshot ? buildLines(m_snap, nowSeconds()) : std::vector<Line>{{L"…", std::nullopt, false}};
    if (lines.empty()) {
        lines.push_back({L"—", std::nullopt, false});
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
    float textW = 0;
    for (const auto& l : lines) {
        ComPtr<IDWriteTextLayout> layout;
        dwriteFactory()->CreateTextLayout(l.text.c_str(), static_cast<UINT32>(l.text.size()), fmt.Get(), 500, 50,
                                          layout.GetAddressOf());
        DWRITE_TEXT_METRICS m{};
        if (layout) {
            layout->GetMetrics(&m);
        }
        textW = std::max(textW, m.widthIncludingTrailingWhitespace);
    }
    const float widthDip = kPadX * 2 + kDot + kDotGap + std::ceil(textW);
    const int w = static_cast<int>(std::ceil(widthDip * scale));
    const int h = tb.bottom - tb.top;
    const int margin = static_cast<int>(kMarginRight * scale);
    // Find a gap between buttons; if UIA fails, assume only the tray area is known.
    std::optional<int> slotX = slot::findSlot(m_haveOccupied ? m_occupied : std::vector<slot::Interval>{},
                                              static_cast<int>(tb.left), static_cast<int>(tray.left), w, margin);
    if (!slotX || h <= 0) {
        hide(); // no room → DisplayManager shows the tray icon
        return;
    }
    const int x = *slotX;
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
            brush->SetColor(textColor);
            const float tx = kPadX + kDot + kDotGap;
            rt->DrawTextW(l.text.c_str(), static_cast<UINT32>(l.text.size()), fmt.Get(),
                          D2D1::RectF(tx, y, widthDip, y + kLineH), brush.Get());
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
