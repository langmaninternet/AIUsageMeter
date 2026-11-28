#include "ui/graphics.h"

#include <windows.h>

namespace aum::ui {

namespace {

D2D1_COLOR_F rgb(unsigned hex, float a = 1.0f) {
    return D2D1::ColorF(static_cast<float>((hex >> 16) & 0xFF) / 255.0f, static_cast<float>((hex >> 8) & 0xFF) / 255.0f,
                        static_cast<float>(hex & 0xFF) / 255.0f, a);
}

} // namespace

ID2D1Factory* d2dFactory() {
    static ComPtr<ID2D1Factory> f = [] {
        ComPtr<ID2D1Factory> p;
        D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, p.GetAddressOf());
        return p;
    }();
    return f.Get();
}

IDWriteFactory* dwriteFactory() {
    static ComPtr<IDWriteFactory> f = [] {
        ComPtr<IDWriteFactory> p;
        DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                            reinterpret_cast<IUnknown**>(p.GetAddressOf()));
        return p;
    }();
    return f.Get();
}

IWICImagingFactory* wicFactory() {
    static ComPtr<IWICImagingFactory> f = [] {
        ComPtr<IWICImagingFactory> p;
        CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(p.GetAddressOf()));
        return p;
    }();
    return f.Get();
}

bool systemUsesDarkTheme() {
    DWORD value = 1;
    DWORD size = sizeof value;
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                     L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &value, &size) != ERROR_SUCCESS) {
        return false;
    }
    return value == 0;
}

Theme makeTheme(bool dark) {
    Theme t;
    t.dark = dark;
    if (dark) {
        t.background = rgb(0x202020);
        t.border = rgb(0x3A3A3A);
        t.text = rgb(0xF2F2F2);
        t.secondary = rgb(0xA6A6A6);
        t.track = rgb(0x3A3A3A);
        t.normal = rgb(0x4CC2FF);
        t.warning = rgb(0xFFC83D);
        t.danger = rgb(0xFF6B6B);
        t.running = rgb(0x6CCB5F);
        t.idle = rgb(0x6E6E6E);
        t.separator = rgb(0x333333);
    } else {
        t.background = rgb(0xF9F9F9);
        t.border = rgb(0xDADADA);
        t.text = rgb(0x1B1B1B);
        t.secondary = rgb(0x5E5E5E);
        t.track = rgb(0xE3E3E3);
        t.normal = rgb(0x0F6CBD);
        t.warning = rgb(0xC78C00);
        t.danger = rgb(0xD13438);
        t.running = rgb(0x107C10);
        t.idle = rgb(0xA0A0A0);
        t.separator = rgb(0xE6E6E6);
    }
    return t;
}

D2D1_COLOR_F levelColor(const Theme& t, double percent) {
    if (percent > 90) {
        return t.danger;
    }
    if (percent >= 70) {
        return t.warning;
    }
    return t.normal;
}

} // namespace aum::ui
