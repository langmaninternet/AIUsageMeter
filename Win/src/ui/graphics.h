#pragma once

// Factory Direct2D/DirectWrite/WIC dùng chung và bảng màu theo theme hệ thống.

#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <wrl/client.h>

namespace aum::ui {

using Microsoft::WRL::ComPtr;

ID2D1Factory* d2dFactory();
IDWriteFactory* dwriteFactory();
IWICImagingFactory* wicFactory();

struct Theme {
    bool dark = true;
    D2D1_COLOR_F background;
    D2D1_COLOR_F border;
    D2D1_COLOR_F text;
    D2D1_COLOR_F secondary;
    D2D1_COLOR_F track;
    D2D1_COLOR_F normal;  // < 70%
    D2D1_COLOR_F warning; // 70–90%
    D2D1_COLOR_F danger;  // > 90%
    D2D1_COLOR_F running; // chấm xanh: CLI đang chạy
    D2D1_COLOR_F idle;
    D2D1_COLOR_F separator;
};

bool systemUsesDarkTheme();
Theme makeTheme(bool dark);

// Màu thanh theo mức dùng (docs/05-ui-widget.md: <70 trung tính, 70–90 vàng, >90 đỏ).
D2D1_COLOR_F levelColor(const Theme& t, double percent);

} // namespace aum::ui
