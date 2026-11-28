#!/usr/bin/env python3
"""Draws the Microsoft Store screenshot Win/MSIX/MainEn.png (1920x1080).

The Windows app is a tray icon only (docs/adr/0003-windows-tray-only.md), so the screenshot shows the
bottom-right corner of a Windows 11 desktop at 150% scale: the taskbar, the AIUsageMeter ring icon
and its tooltip, plus a short headline. Everything is drawn from code with made-up demo numbers:
never put a capture of real usage into the repo (AGENTS.md, Security & privacy).

The tooltip text mirrors ui/format.cpp usageSummary(): "<CLI> <window> <percent> · reset <HH:MM>",
and the ring colors mirror ui/graphics.cpp makeTheme(dark) / levelColor(). Update this script when those change.

Usage: python Win/scripts/make_screenshot.py   (needs Pillow)
"""

import math
import os

from PIL import Image, ImageDraw, ImageFilter, ImageFont

WIN = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(WIN, "MSIX", "MainEn.png")

W, H = 1920, 1080
SCALE = 1.5  # Windows display scale being simulated
FONT = r"C:\Windows\Fonts\segoeui.ttf"
FONT_BOLD = r"C:\Windows\Fonts\seguisb.ttf"
SYMBOLS = r"C:\Windows\Fonts\segmdl2.ttf"  # Segoe MDL2 Assets (tray glyphs)

# Demo data (made up). Tooltip lines exactly as usageSummary() formats them.
TOOLTIP = ["Claude Code 5h 42% · reset 16:20", "Codex 5h 76% · reset 14:45"]
WORST_PERCENT = 76  # the tray ring shows the most constrained window
NORMAL, WARNING, DANGER = (0x4C, 0xC2, 0xFF), (0xFF, 0xC8, 0x3D), (0xFF, 0x6B, 0x6B)


def s(v):
    return round(v * SCALE)


def font(path, size):
    return ImageFont.truetype(path, s(size))


def wallpaper():
    img = Image.new("RGB", (W, H))
    d = ImageDraw.Draw(img)
    for y in range(H):
        t = y / (H - 1)
        d.line([(0, y), (W, y)], fill=(round(18 + 10 * t), round(34 + 20 * t), round(78 + 30 * t)))
    glow = Image.new("RGB", (W, H), (0, 0, 0))
    ImageDraw.Draw(glow).ellipse([900, 80, 2100, 1100], fill=(40, 90, 150))
    return Image.blend(img, glow.filter(ImageFilter.GaussianBlur(220)), 0.35)


def tray_ring(size, percent):
    """Same drawing as TrayIcon::renderIcon on a dark taskbar, supersampled."""
    ss = 8
    px = size * ss
    img = Image.new("RGBA", (px, px), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    stroke = max(2 * ss, round(px * 0.17))
    r = px / 2 - stroke / 2 - ss / 2
    c = px / 2
    box = [c - r - stroke / 2, c - r - stroke / 2, c + r + stroke / 2, c + r + stroke / 2]
    d.ellipse(box, outline=(255, 255, 255, 72), width=stroke)
    color = DANGER if percent > 90 else WARNING if percent >= 70 else NORMAL
    d.arc(box, -90, -90 + 360 * percent / 100, fill=color + (255,), width=stroke)
    for ang in (-90, -90 + 360 * percent / 100):  # round caps
        x = c + r * math.cos(math.radians(ang))
        y = c + r * math.sin(math.radians(ang))
        d.ellipse([x - stroke / 2, y - stroke / 2, x + stroke / 2, y + stroke / 2], fill=color + (255,))
    return img.resize((size, size), Image.LANCZOS)


def main():
    img = wallpaper().convert("RGBA")
    d = ImageDraw.Draw(img)

    # Headline (top left).
    d.text((120, 150), "Your AI CLI limits,", font=font(FONT_BOLD, 44), fill=(255, 255, 255))
    d.text((120, 150 + s(56)), "right in the tray.", font=font(FONT_BOLD, 44), fill=(255, 255, 255))
    y = 150 + s(140)
    for line in ("Claude Code and Codex usage in one icon",
                 "Exact reset time of every limit window",
                 "Tiny native app, no account, no telemetry"):
        d.ellipse([124, y + s(11), 124 + s(8), y + s(19)], fill=NORMAL)
        d.text((124 + s(22), y), line, font=font(FONT, 20), fill=(210, 222, 240))
        y += s(36)

    # Taskbar (Windows 11 dark, 48 px at 100%).
    th = s(48)
    top = H - th
    bar = Image.new("RGBA", (W, th), (32, 32, 32, 242))
    img.alpha_composite(bar, (0, top))
    d.line([(0, top), (W, top)], fill=(255, 255, 255, 30))

    # Clock.
    clock_right = W - s(14)
    for i, (txt, f) in enumerate((("14:05", font(FONT, 12)), ("11/28/2026", font(FONT, 12)))):
        tw = d.textlength(txt, font=f)
        d.text((clock_right - tw, top + s(7) + i * s(17)), txt, font=f, fill=(255, 255, 255))
    x = clock_right - s(76)

    # System glyphs: battery, volume, network (Segoe MDL2 Assets), then the app's ring icon, then the chevron.
    sym = font(SYMBOLS, 15)
    for glyph in ("\uE850", "\uE995", "\uE701"):
        x -= s(26)
        d.text((x, top + s(16)), glyph, font=sym, fill=(255, 255, 255))
    icon = s(16)
    x -= s(36)
    hover = Image.new("RGBA", (s(32), s(40)), (0, 0, 0, 0))
    ImageDraw.Draw(hover).rounded_rectangle([0, 0, s(32) - 1, s(40) - 1], radius=s(4), fill=(255, 255, 255, 22))
    img.alpha_composite(hover, (x - s(8), top + s(4)))
    img.alpha_composite(tray_ring(icon, WORST_PERCENT), (x, top + (th - icon) // 2))
    icon_center = x + icon // 2
    d.text((x - s(30), top + s(16)), "\uE70E", font=font(SYMBOLS, 12), fill=(255, 255, 255))  # ^ overflow

    # Tooltip above the ring icon (Windows 11 dark tooltip).
    tf = font(FONT, 12)
    pad_x, pad_y, line_h = s(9), s(6), s(17)
    tw = max(d.textlength(t, font=tf) for t in TOOLTIP) + 2 * pad_x
    tht = line_h * len(TOOLTIP) + 2 * pad_y
    tx = min(W - s(8) - tw, icon_center - tw / 2)
    ty = top - s(12) - tht
    shadow = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    ImageDraw.Draw(shadow).rounded_rectangle([tx, ty + s(2), tx + tw, ty + tht + s(2)], radius=s(5), fill=(0, 0, 0, 120))
    img.alpha_composite(shadow.filter(ImageFilter.GaussianBlur(s(6))))
    d = ImageDraw.Draw(img)
    d.rounded_rectangle([tx, ty, tx + tw, ty + tht], radius=s(5), fill=(43, 43, 43), outline=(70, 70, 70))
    for i, t in enumerate(TOOLTIP):
        d.text((tx + pad_x, ty + pad_y + i * line_h), t, font=tf, fill=(255, 255, 255))

    img.convert("RGB").save(OUT, optimize=True)
    print("wrote", OUT)


if __name__ == "__main__":
    main()
