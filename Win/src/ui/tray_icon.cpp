#include "ui/tray_icon.h"

#include "ui/format.h"
#include "ui/graphics.h"

#include <shellapi.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

namespace aum::ui {

namespace {

constexpr UINT kIconId = 1;

// The taskbar uses the "system" theme (SystemUsesLightTheme), which may differ from the app theme.
bool taskbarIsDark() {
    DWORD value = 0;
    DWORD size = sizeof value;
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                     L"SystemUsesLightTheme", RRF_RT_REG_DWORD, nullptr, &value, &size) != ERROR_SUCCESS) {
        return true;
    }
    return value == 0;
}

void copyTip(wchar_t (&dst)[128], const std::wstring& src) {
    wcsncpy_s(dst, src.c_str(), _TRUNCATE);
}

} // namespace

TrayIcon::~TrayIcon() {
    remove();
    if (m_icon) {
        DestroyIcon(m_icon);
    }
}

bool TrayIcon::add(HWND owner, UINT callbackMsg) {
    m_owner = owner;
    m_msg = callbackMsg;
    if (!m_icon) {
        m_iconSize = static_cast<UINT>(GetSystemMetricsForDpi(SM_CXSMICON, GetDpiForWindow(owner)));
        m_iconDark = taskbarIsDark();
        m_icon = renderIcon(std::nullopt, m_iconSize, m_iconDark);
        m_iconPercent = -1;
    }
    NOTIFYICONDATAW nid{sizeof nid};
    nid.hWnd = owner;
    nid.uID = kIconId;
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    nid.uCallbackMessage = callbackMsg;
    nid.hIcon = m_icon;
    copyTip(nid.szTip, m_tip.empty() ? L"AIUsageMeter" : m_tip);
    m_added = Shell_NotifyIconW(NIM_ADD, &nid) != FALSE;
    if (m_added) {
        nid.uVersion = NOTIFYICON_VERSION_4;
        Shell_NotifyIconW(NIM_SETVERSION, &nid);
    }
    return m_added;
}

void TrayIcon::remove() {
    if (!m_added) {
        return;
    }
    NOTIFYICONDATAW nid{sizeof nid};
    nid.hWnd = m_owner;
    nid.uID = kIconId;
    Shell_NotifyIconW(NIM_DELETE, &nid);
    m_added = false;
}

void TrayIcon::update(const UsageSnapshot& snap, SysSeconds now) {
    // The window closest to its limit across all providers.
    std::optional<double> worst;
    std::wstring tip;
    for (const auto& p : snap.providers) {
        if (!p.installed) {
            continue;
        }
        const UsageWindow* w = mostConstrained(p);
        if (!tip.empty()) {
            tip += L"\n";
        }
        tip += widen(displayName(p.id));
        if (w) {
            tip += L" " + widen(w->label) + L" " + widen(percentText(*w));
            if (w->resetsAt) {
                tip += L" · reset " + widen(localTime(*w->resetsAt, now));
            }
            if (w->usedPercent && (!worst || *w->usedPercent > *worst)) {
                worst = *w->usedPercent;
            }
        } else if (p.lastError) {
            tip += L": " + widen(errorText(*p.lastError, p.id));
        }
    }
    if (tip.empty()) {
        tip = L"AIUsageMeter";
    }

    int pctKey = worst ? static_cast<int>(std::lround(*worst)) : -1;
    bool dark = taskbarIsDark();
    UINT size = static_cast<UINT>(GetSystemMetricsForDpi(SM_CXSMICON, GetDpiForWindow(m_owner)));
    UINT flags = 0;
    if (m_iconPercent != pctKey || m_iconDark != dark || m_iconSize != size || !m_icon) {
        HICON icon = renderIcon(worst, size, dark);
        if (icon) {
            if (m_icon) {
                DestroyIcon(m_icon);
            }
            m_icon = icon;
            m_iconPercent = pctKey;
            m_iconDark = dark;
            m_iconSize = size;
            flags |= NIF_ICON;
        }
    }
    if (tip != m_tip) {
        m_tip = tip;
        flags |= NIF_TIP | NIF_SHOWTIP;
    }
    if (!flags || !m_added) {
        return;
    }
    NOTIFYICONDATAW nid{sizeof nid};
    nid.hWnd = m_owner;
    nid.uID = kIconId;
    nid.uFlags = flags;
    nid.hIcon = m_icon;
    copyTip(nid.szTip, m_tip);
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

void TrayIcon::notify(const std::wstring& title, const std::wstring& text) {
    if (!m_added) {
        return;
    }
    NOTIFYICONDATAW nid{sizeof nid};
    nid.hWnd = m_owner;
    nid.uID = kIconId;
    nid.uFlags = NIF_INFO;
    nid.dwInfoFlags = NIIF_INFO | NIIF_RESPECT_QUIET_TIME;
    wcsncpy_s(nid.szInfoTitle, title.c_str(), _TRUNCATE);
    wcsncpy_s(nid.szInfo, text.c_str(), _TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

HICON TrayIcon::renderIcon(std::optional<double> percent, UINT size, bool darkTaskbar) {
    if (size == 0) {
        size = 16;
    }
    ComPtr<IWICBitmap> bitmap;
    if (!wicFactory() || FAILED(wicFactory()->CreateBitmap(size, size, GUID_WICPixelFormat32bppPBGRA,
                                                             WICBitmapCacheOnLoad, bitmap.GetAddressOf()))) {
        return nullptr;
    }
    ComPtr<ID2D1RenderTarget> rt;
    auto props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
                                              D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    if (FAILED(d2dFactory()->CreateWicBitmapRenderTarget(bitmap.Get(), props, rt.GetAddressOf()))) {
        return nullptr;
    }
    Theme theme = makeTheme(darkTaskbar);
    const float s = static_cast<float>(size);
    const float stroke = std::max(2.0f, s * 0.17f);
    const float radius = s / 2 - stroke / 2 - 0.5f;
    const D2D1_POINT_2F c = D2D1::Point2F(s / 2, s / 2);

    ComPtr<ID2D1SolidColorBrush> brush;
    rt->CreateSolidColorBrush(theme.track, brush.GetAddressOf());
    rt->BeginDraw();
    rt->Clear(D2D1::ColorF(0, 0, 0, 0));
    // Background ring
    D2D1_COLOR_F track = darkTaskbar ? D2D1::ColorF(1, 1, 1, 0.28f) : D2D1::ColorF(0, 0, 0, 0.22f);
    brush->SetColor(track);
    rt->DrawEllipse(D2D1::Ellipse(c, radius, radius), brush.Get(), stroke);

    if (percent) {
        double pct = std::clamp(*percent, 0.0, 100.0);
        brush->SetColor(levelColor(theme, pct));
        if (pct >= 99.5) {
            rt->DrawEllipse(D2D1::Ellipse(c, radius, radius), brush.Get(), stroke);
        } else if (pct > 0.5) {
            // Arc from 12 o'clock, clockwise.
            double angle = pct / 100.0 * 2 * std::numbers::pi;
            ComPtr<ID2D1PathGeometry> path;
            d2dFactory()->CreatePathGeometry(path.GetAddressOf());
            ComPtr<ID2D1GeometrySink> sink;
            path->Open(sink.GetAddressOf());
            D2D1_POINT_2F start = D2D1::Point2F(c.x, c.y - radius);
            D2D1_POINT_2F end = D2D1::Point2F(c.x + radius * static_cast<float>(std::sin(angle)),
                                              c.y - radius * static_cast<float>(std::cos(angle)));
            sink->BeginFigure(start, D2D1_FIGURE_BEGIN_HOLLOW);
            sink->AddArc(D2D1::ArcSegment(end, D2D1::SizeF(radius, radius), 0, D2D1_SWEEP_DIRECTION_CLOCKWISE,
                                          angle > std::numbers::pi ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL));
            sink->EndFigure(D2D1_FIGURE_END_OPEN);
            sink->Close();
            ComPtr<ID2D1StrokeStyle> style;
            D2D1_STROKE_STYLE_PROPERTIES sp{};
            sp.startCap = sp.endCap = D2D1_CAP_STYLE_ROUND;
            d2dFactory()->CreateStrokeStyle(sp, nullptr, 0, style.GetAddressOf());
            rt->DrawGeometry(path.Get(), brush.Get(), stroke, style.Get());
        }
        // Center dot when near the limit, visible even on a 16px icon.
        if (pct > 90) {
            rt->FillEllipse(D2D1::Ellipse(c, s * 0.14f, s * 0.14f), brush.Get());
        }
    }
    if (FAILED(rt->EndDraw())) {
        return nullptr;
    }

    // WIC (premultiplied) → 32bpp DIB (straight alpha) → HICON.
    std::vector<BYTE> px(static_cast<std::size_t>(size) * size * 4);
    bitmap->CopyPixels(nullptr, size * 4, static_cast<UINT>(px.size()), px.data());
    for (std::size_t i = 0; i < px.size(); i += 4) {
        BYTE a = px[i + 3];
        if (a && a < 255) {
            for (int k = 0; k < 3; ++k) {
                px[i + k] = static_cast<BYTE>(std::min(255, px[i + k] * 255 / a));
            }
        }
    }
    BITMAPV5HEADER bi{};
    bi.bV5Size = sizeof bi;
    bi.bV5Width = static_cast<LONG>(size);
    bi.bV5Height = -static_cast<LONG>(size);
    bi.bV5Planes = 1;
    bi.bV5BitCount = 32;
    bi.bV5Compression = BI_BITFIELDS;
    bi.bV5RedMask = 0x00FF0000;
    bi.bV5GreenMask = 0x0000FF00;
    bi.bV5BlueMask = 0x000000FF;
    bi.bV5AlphaMask = 0xFF000000;
    void* bits = nullptr;
    HDC dc = GetDC(nullptr);
    HBITMAP color = CreateDIBSection(dc, reinterpret_cast<BITMAPINFO*>(&bi), DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, dc);
    if (!color) {
        return nullptr;
    }
    memcpy(bits, px.data(), px.size());
    // All-zero 1bpp mask (rows WORD-aligned); for a 32bpp icon with alpha, the mask is only a fallback.
    std::vector<BYTE> maskBits(static_cast<std::size_t>((size + 15) / 16 * 2) * size, 0);
    HBITMAP mask = CreateBitmap(static_cast<int>(size), static_cast<int>(size), 1, 1, maskBits.data());
    ICONINFO ii{TRUE, 0, 0, mask, color};
    HICON icon = CreateIconIndirect(&ii);
    DeleteObject(color);
    DeleteObject(mask);
    return icon;
}

} // namespace aum::ui
