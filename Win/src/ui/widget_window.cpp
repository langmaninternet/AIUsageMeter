#include "ui/widget_window.h"

#include "ui/format.h"

#include <dwmapi.h>
#include <windowsx.h>

#include <algorithm>
#include <chrono>

namespace aum::ui {

namespace {

constexpr wchar_t kClassName[] = L"AIUsageMeter.Widget";

// Layout (DIP)
constexpr float kWidth = 320;
constexpr float kPad = 12;
constexpr float kHeaderH = 24;
constexpr float kRowH = 20;
constexpr float kNoteH = 18;
constexpr float kGap = 6;
constexpr float kLabelW = 78;
constexpr float kPctW = 42;
constexpr float kResetW = 64;
constexpr float kCompactRowH = 24;
constexpr float kCompactNameW = 96;

std::vector<const ProviderStatus*> visibleProviders(const UsageSnapshot& s) {
    std::vector<const ProviderStatus*> out;
    for (const auto& p : s.providers) {
        if (p.installed) {
            out.push_back(&p);
        }
    }
    return out;
}

// Note under a provider: an error, or "Last updated X ago" when the data is stale.
std::wstring noteFor(const ProviderStatus& p, SysSeconds now, bool& isWarning) {
    isWarning = false;
    if (p.lastError) {
        isWarning = p.lastError->code == ErrorCode::TokenExpired || p.lastError->code == ErrorCode::NotAuthenticated;
        return widen(errorText(*p.lastError, p.id));
    }
    if (p.dataAsOf && now - *p.dataAsOf > std::chrono::minutes(30)) {
        return L"Last updated " + widen(ageText(*p.dataAsOf, now)) + L" ago";
    }
    return {};
}

std::wstring resetText(const UsageWindow& w, SysSeconds now) {
    if (!w.resetsAt) {
        return {};
    }
    if (*w.resetsAt - now > std::chrono::hours(24)) {
        return widen(localTime(*w.resetsAt, now));
    }
    return widen(countdown(*w.resetsAt, now));
}

SysSeconds nowSeconds() {
    return std::chrono::time_point_cast<std::chrono::seconds>(std::chrono::system_clock::now());
}

} // namespace

WidgetWindow::~WidgetWindow() {
    if (m_hwnd) {
        DestroyWindow(m_hwnd);
    }
}

bool WidgetWindow::create(HINSTANCE instance, const WidgetConfig& cfg, Callbacks cb) {
    m_cb = std::move(cb);
    m_compact = cfg.compact;
    m_theme = makeTheme(systemUsesDarkTheme());

    WNDCLASSEXW wc{sizeof wc};
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = &WidgetWindow::wndProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kClassName;
    RegisterClassExW(&wc);

    DWORD ex = WS_EX_TOOLWINDOW | (cfg.alwaysOnTop ? WS_EX_TOPMOST : 0);
    m_hwnd = CreateWindowExW(ex, kClassName, L"AIUsageMeter", WS_POPUP, 0, 0, 100, 100, nullptr, nullptr, instance,
                             this);
    if (!m_hwnd) {
        return false;
    }
    m_dpi = GetDpiForWindow(m_hwnd);

    // Rounded corners + border per Windows 11 (silently ignored on Windows 10).
    DWM_WINDOW_CORNER_PREFERENCE corner = DWMWCP_ROUND;
    DwmSetWindowAttribute(m_hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof corner);
    BOOL dark = m_theme.dark;
    DwmSetWindowAttribute(m_hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof dark);

    createTextFormats();

    // Position: use the saved position if it is still on a monitor, else the primary monitor's bottom-right corner.
    int w = static_cast<int>(px(kWidth));
    int h = static_cast<int>(px(contentHeight()));
    bool placed = false;
    if (cfg.x && cfg.y) {
        POINT pt{*cfg.x + 10, *cfg.y + 10};
        if (MonitorFromPoint(pt, MONITOR_DEFAULTTONULL)) {
            SetWindowPos(m_hwnd, nullptr, *cfg.x, *cfg.y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
            m_anchorBottom = false;
            placed = true;
        }
    }
    if (!placed) {
        RECT work{};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        int margin = static_cast<int>(px(12));
        SetWindowPos(m_hwnd, nullptr, work.right - w - margin, work.bottom - h - margin, w, h,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        m_anchorBottom = true;
    }
    return true;
}

void WidgetWindow::createTextFormats() {
    auto* dw = dwriteFactory();
    auto make = [&](float size, DWRITE_FONT_WEIGHT weight, DWRITE_FONT_STYLE style, ComPtr<IDWriteTextFormat>& out) {
        out.Reset();
        dw->CreateTextFormat(L"Segoe UI", nullptr, weight, style, DWRITE_FONT_STRETCH_NORMAL, size, L"en-us",
                             out.GetAddressOf());
        if (out) {
            out->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            out->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
            ComPtr<IDWriteInlineObject> ellipsis;
            dw->CreateEllipsisTrimmingSign(out.Get(), ellipsis.GetAddressOf());
            out->SetTrimming(&trim, ellipsis.Get());
        }
    };
    make(13.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL, m_title);
    make(12.0f, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, m_body);
    make(12.0f, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_ITALIC, m_bodyItalic);
    make(11.0f, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, m_small);
}

void WidgetWindow::setSnapshot(const UsageSnapshot& snap) {
    m_snap = snap;
    m_hasSnapshot = true;
    updateSize();
    invalidate();
}

void WidgetWindow::setCompact(bool compact) {
    m_compact = compact;
    updateSize();
    invalidate();
}

void WidgetWindow::setTopmost(bool topmost) {
    SetWindowPos(m_hwnd, topmost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

void WidgetWindow::show(bool v) {
    ShowWindow(m_hwnd, v ? SW_SHOWNOACTIVATE : SW_HIDE);
    if (v) {
        invalidate();
    }
}

bool WidgetWindow::visible() const {
    return IsWindowVisible(m_hwnd) != FALSE;
}

void WidgetWindow::refreshTheme() {
    m_theme = makeTheme(systemUsesDarkTheme());
    BOOL dark = m_theme.dark;
    DwmSetWindowAttribute(m_hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof dark);
    invalidate();
}

void WidgetWindow::invalidate() {
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

float WidgetWindow::contentHeight() const {
    float h = kPad * 2;
    if (!m_hasSnapshot) {
        return h + kRowH;
    }
    auto providers = visibleProviders(m_snap);
    if (providers.empty()) {
        return h + kRowH;
    }
    auto now = nowSeconds();
    for (std::size_t i = 0; i < providers.size(); ++i) {
        const auto& p = *providers[i];
        if (m_compact) {
            h += kCompactRowH;
            continue;
        }
        if (i > 0) {
            h += kGap * 2 + 1;
        }
        h += kHeaderH + kRowH * static_cast<float>(p.windows.size());
        bool warn = false;
        if (!noteFor(p, now, warn).empty()) {
            h += kNoteH;
        }
    }
    return h;
}

void WidgetWindow::updateSize() {
    RECT r{};
    GetWindowRect(m_hwnd, &r);
    int w = static_cast<int>(px(kWidth));
    int h = static_cast<int>(px(contentHeight()));
    if (r.right - r.left == w && r.bottom - r.top == h) {
        return;
    }
    int y = m_anchorBottom ? r.bottom - h : r.top;
    SetWindowPos(m_hwnd, nullptr, r.left, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
    if (m_rt) {
        m_rt->Resize(D2D1::SizeU(static_cast<UINT32>(w), static_cast<UINT32>(h)));
    }
}

bool WidgetWindow::ensureTarget() {
    if (m_rt) {
        return true;
    }
    RECT rc{};
    GetClientRect(m_hwnd, &rc);
    // Software: the widget redraws only once a minute; skip loading the GPU driver (hundreds of MB shared working set).
    auto props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
                                              D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE),
                                              static_cast<float>(m_dpi), static_cast<float>(m_dpi));
    auto hwndProps =
        D2D1::HwndRenderTargetProperties(m_hwnd, D2D1::SizeU(static_cast<UINT32>(rc.right), static_cast<UINT32>(rc.bottom)));
    if (FAILED(d2dFactory()->CreateHwndRenderTarget(props, hwndProps, m_rt.GetAddressOf()))) {
        return false;
    }
    m_rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    m_rt->CreateSolidColorBrush(m_theme.text, m_brush.GetAddressOf());
    return true;
}

void WidgetWindow::drawText(const std::wstring& s, IDWriteTextFormat* fmt, D2D1_RECT_F r, D2D1_COLOR_F c,
                            DWRITE_TEXT_ALIGNMENT align) {
    if (!fmt || s.empty()) {
        return;
    }
    fmt->SetTextAlignment(align);
    m_brush->SetColor(c);
    m_rt->DrawTextW(s.c_str(), static_cast<UINT32>(s.size()), fmt, r, m_brush.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

float WidgetWindow::textWidth(const std::wstring& s, IDWriteTextFormat* fmt) const {
    ComPtr<IDWriteTextLayout> layout;
    if (FAILED(dwriteFactory()->CreateTextLayout(s.c_str(), static_cast<UINT32>(s.size()), fmt, 1000, 100,
                                                 layout.GetAddressOf()))) {
        return 0;
    }
    DWRITE_TEXT_METRICS m{};
    layout->GetMetrics(&m);
    return m.widthIncludingTrailingWhitespace;
}

void WidgetWindow::drawBar(D2D1_RECT_F r, const UsageWindow& w) {
    float h = 6;
    float cy = (r.top + r.bottom) / 2;
    D2D1_ROUNDED_RECT track{D2D1::RectF(r.left, cy - h / 2, r.right, cy + h / 2), h / 2, h / 2};
    m_brush->SetColor(m_theme.track);
    m_rt->FillRoundedRectangle(track, m_brush.Get());
    if (!w.usedPercent) {
        return;
    }
    float pct = static_cast<float>(std::clamp(*w.usedPercent, 0.0, 100.0));
    float fillW = (r.right - r.left) * pct / 100.0f;
    if (fillW < 0.5f) {
        return;
    }
    fillW = std::max(fillW, h); // wide enough to show the rounded end
    auto color = levelColor(m_theme, pct);
    if (w.confidence == Confidence::Estimated) {
        color.a = 0.55f;
    }
    D2D1_ROUNDED_RECT fill{D2D1::RectF(r.left, cy - h / 2, r.left + fillW, cy + h / 2), h / 2, h / 2};
    m_brush->SetColor(color);
    m_rt->FillRoundedRectangle(fill, m_brush.Get());
}

void WidgetWindow::render() {
    if (!ensureTarget()) {
        return;
    }
    m_rt->BeginDraw();
    m_rt->Clear(m_theme.background);
    const float width = kWidth;
    float y = kPad;
    const auto now = nowSeconds();
    auto providers = m_hasSnapshot ? visibleProviders(m_snap) : std::vector<const ProviderStatus*>{};

    if (!m_hasSnapshot || providers.empty()) {
        drawText(m_hasSnapshot ? L"No AI CLI found (Claude Code, Codex)" : L"Loading…", m_body.Get(),
                 D2D1::RectF(kPad, y, width - kPad, y + kRowH), m_theme.secondary);
    }

    for (std::size_t i = 0; i < providers.size(); ++i) {
        const auto& p = *providers[i];
        const bool running = p.runningProcesses > 0;

        if (m_compact) {
            const UsageWindow* w = mostConstrained(p);
            float cy = y + kCompactRowH / 2;
            m_brush->SetColor(running ? m_theme.running : m_theme.idle);
            m_rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(kPad + 4, cy), 4, 4), m_brush.Get());
            drawText(widen(displayName(p.id)), m_title.Get(), D2D1::RectF(kPad + 14, y, kPad + kCompactNameW, y + kCompactRowH),
                     m_theme.text);
            float right = width - kPad;
            if (w) {
                drawText(resetText(*w, now), m_body.Get(), D2D1::RectF(right - kResetW, y, right, y + kCompactRowH),
                         m_theme.secondary, DWRITE_TEXT_ALIGNMENT_TRAILING);
                right -= kResetW;
                bool est = w->confidence == Confidence::Estimated;
                drawText(widen(percentText(*w)), est ? m_bodyItalic.Get() : m_body.Get(),
                         D2D1::RectF(right - kPctW, y, right, y + kCompactRowH), m_theme.text,
                         DWRITE_TEXT_ALIGNMENT_TRAILING);
                right -= kPctW + 6;
                drawBar(D2D1::RectF(kPad + kCompactNameW + 4, y, right, y + kCompactRowH), *w);
            }
            y += kCompactRowH;
            continue;
        }

        if (i > 0) {
            y += kGap;
            m_brush->SetColor(m_theme.separator);
            m_rt->FillRectangle(D2D1::RectF(kPad, y, width - kPad, y + 1), m_brush.Get());
            y += 1 + kGap;
        }

        // Header: ● Name  Plan                          ⟳ 1m
        float cy = y + kHeaderH / 2;
        m_brush->SetColor(running ? m_theme.running : m_theme.idle);
        m_rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(kPad + 4, cy), 4, 4), m_brush.Get());
        std::wstring name = widen(displayName(p.id));
        float nameX = kPad + 14;
        float nameW = textWidth(name, m_title.Get());
        drawText(name, m_title.Get(), D2D1::RectF(nameX, y, nameX + nameW + 2, y + kHeaderH), m_theme.text);
        if (!p.plan.empty()) {
            drawText(widen(p.plan), m_body.Get(), D2D1::RectF(nameX + nameW + 8, y, width - kPad - 50, y + kHeaderH),
                     m_theme.secondary);
        }
        if (p.dataAsOf) {
            drawText(L"⟳ " + widen(ageText(*p.dataAsOf, now)), m_small.Get(),
                     D2D1::RectF(width - kPad - 50, y, width - kPad, y + kHeaderH), m_theme.secondary,
                     DWRITE_TEXT_ALIGNMENT_TRAILING);
        }
        y += kHeaderH;

        // Windows: label  ████░░░  68%  1:42
        for (const auto& w : p.windows) {
            bool est = w.confidence == Confidence::Estimated;
            drawText(widen(w.label), m_body.Get(), D2D1::RectF(kPad, y, kPad + kLabelW, y + kRowH), m_theme.secondary);
            float right = width - kPad;
            std::wstring reset = resetText(w, now);
            if (reset.empty() && w.tokens) {
                reset = widen(compactNumber(*w.tokens)) + L" tok";
            }
            drawText(reset, m_body.Get(), D2D1::RectF(right - kResetW, y, right, y + kRowH), m_theme.secondary,
                     DWRITE_TEXT_ALIGNMENT_TRAILING);
            right -= kResetW;
            std::wstring pct = widen(percentText(w));
            if (est && !w.usedPercent && w.tokens) {
                pct = L"~" + widen(compactNumber(*w.tokens));
            }
            drawText(pct, est ? m_bodyItalic.Get() : m_body.Get(), D2D1::RectF(right - kPctW, y, right, y + kRowH),
                     m_theme.text, DWRITE_TEXT_ALIGNMENT_TRAILING);
            right -= kPctW + 6;
            drawBar(D2D1::RectF(kPad + kLabelW, y, right, y + kRowH), w);
            y += kRowH;
        }

        bool warn = false;
        std::wstring note = noteFor(p, now, warn);
        if (!note.empty()) {
            drawText(note, m_small.Get(), D2D1::RectF(kPad, y, width - kPad, y + kNoteH),
                     warn ? m_theme.warning : m_theme.secondary);
            y += kNoteH;
        }
    }

    HRESULT hr = m_rt->EndDraw();
    if (hr == D2DERR_RECREATE_TARGET) {
        m_brush.Reset();
        m_rt.Reset();
    }
}

LRESULT CALLBACK WidgetWindow::wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    WidgetWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        self = static_cast<WidgetWindow*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->m_hwnd = hwnd;
    } else {
        self = reinterpret_cast<WidgetWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) {
        return self->handle(msg, wp, lp);
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT WidgetWindow::handle(UINT msg, WPARAM wp, LPARAM lp) {
    const HWND hwnd = m_hwnd;
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(m_hwnd, &ps);
        render();
        EndPaint(m_hwnd, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_SIZE:
        if (m_rt) {
            m_rt->Resize(D2D1::SizeU(LOWORD(lp), HIWORD(lp)));
        }
        return 0;
    case WM_NCHITTEST: {
        // The whole widget is a drag area for moving it.
        LRESULT hit = DefWindowProcW(m_hwnd, msg, wp, lp);
        return hit == HTCLIENT ? HTCAPTION : hit;
    }
    case WM_NCRBUTTONUP:
    case WM_CONTEXTMENU: {
        POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        if (msg == WM_CONTEXTMENU && pt.x == -1 && pt.y == -1) {
            RECT r{};
            GetWindowRect(m_hwnd, &r);
            pt = {r.left, r.top};
        }
        if (m_cb.onContextMenu) {
            m_cb.onContextMenu(pt);
        }
        return 0;
    }
    case WM_NCLBUTTONDBLCLK: return 0; // no maximize
    case WM_EXITSIZEMOVE: {
        RECT r{};
        GetWindowRect(m_hwnd, &r);
        m_anchorBottom = false;
        if (m_cb.onMoved) {
            m_cb.onMoved(r.left, r.top);
        }
        return 0;
    }
    case WM_DPICHANGED: {
        m_dpi = HIWORD(wp);
        auto* suggested = reinterpret_cast<RECT*>(lp);
        m_rt.Reset();
        m_brush.Reset();
        SetWindowPos(m_hwnd, nullptr, suggested->left, suggested->top, static_cast<int>(px(kWidth)),
                     static_cast<int>(px(contentHeight())), SWP_NOZORDER | SWP_NOACTIVATE);
        invalidate();
        return 0;
    }
    case WM_SETTINGCHANGE:
        if (lp && lstrcmpiW(reinterpret_cast<LPCWSTR>(lp), L"ImmersiveColorSet") == 0) {
            refreshTheme();
        }
        break;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_DESTROY:
        m_rt.Reset();
        m_brush.Reset();
        break;
    case WM_NCDESTROY: m_hwnd = nullptr; break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace aum::ui
