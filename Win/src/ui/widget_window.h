#pragma once

// Desktop widget: borderless rounded window, drawn with Direct2D (docs/05-ui-widget.md#widget-layout-default-size-320auto).
// Redraws only when the snapshot changes or each minute (countdown); no continuous render loop.

#include "config/config.h"
#include "model/types.h"
#include "ui/graphics.h"

#include <windows.h>

#include <functional>

namespace aum::ui {

class WidgetWindow {
public:
    struct Callbacks {
        std::function<void(POINT screen)> onContextMenu;
        std::function<void(int x, int y)> onMoved;
    };

    WidgetWindow() = default;
    ~WidgetWindow();
    WidgetWindow(const WidgetWindow&) = delete;
    WidgetWindow& operator=(const WidgetWindow&) = delete;

    bool create(HINSTANCE instance, const WidgetConfig& cfg, Callbacks cb);
    void setSnapshot(const UsageSnapshot& snap);
    void setCompact(bool compact);
    void setTopmost(bool topmost);
    void show(bool visible);
    bool visible() const;
    void refreshTheme();
    void invalidate();
    HWND hwnd() const { return m_hwnd; }

private:
    HWND m_hwnd = nullptr;
    Callbacks m_cb;
    UsageSnapshot m_snap;
    bool m_hasSnapshot = false;
    bool m_compact = false;
    bool m_anchorBottom = true; // default: anchored at the bottom so it stays by the taskbar when the height changes
    UINT m_dpi = 96;
    Theme m_theme;

    ComPtr<ID2D1HwndRenderTarget> m_rt;
    ComPtr<ID2D1SolidColorBrush> m_brush;
    ComPtr<IDWriteTextFormat> m_title, m_body, m_bodyItalic, m_small;

    static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT handle(UINT msg, WPARAM wp, LPARAM lp);

    void createTextFormats();
    bool ensureTarget();
    void render();
    float contentHeight() const; // DIP
    void updateSize();
    float px(float dip) const { return dip * static_cast<float>(m_dpi) / 96.0f; }

    void drawText(const std::wstring& s, IDWriteTextFormat* fmt, D2D1_RECT_F r, D2D1_COLOR_F c,
                  DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING);
    float textWidth(const std::wstring& s, IDWriteTextFormat* fmt) const;
    void drawBar(D2D1_RECT_F r, const UsageWindow& w);
};

} // namespace aum::ui
