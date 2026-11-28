#!/usr/bin/env python3
"""Draws the AIUsageMeter icon and every Microsoft Store image from code (no source artwork).

Motif: the same ring gauge as the tray icon (docs/05-ui-widget.md), on a navy rounded square.
The ring is 70% full, green fading to amber, with a dot at its end ("time until reset").

Writes (paths relative to Win/):
  src/app/aum.ico                              exe icon (16-256 px, PNG frames)
  MSIX/Assets/*.png                            package images referenced by Package.appxmanifest
                                               (base name + scale-100..400, Square44x44 targetsize plated/unplated)
  MSIX/01_Poster_2x3_1440x2160.png ... 06_*    Store listing art (names/sizes expected by Store Release Manager,
                                               see docs/08-store-release.md)

Usage: python Win/scripts/make_icons.py [--name "AIUsageMeter"] [--tagline "..."]
Needs Pillow (pip install pillow). Re-run after a product rename; the output is deterministic.
"""

import argparse
import io
import math
import os
import struct

from PIL import Image, ImageDraw, ImageFilter, ImageFont

WIN = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RES = os.path.join(WIN, "src", "app")
MSIX = os.path.join(WIN, "MSIX")
ASSETS = os.path.join(MSIX, "Assets")

SS = 4  # supersampling factor
BG_TOP = (22, 38, 84)
BG_BOTTOM = (10, 18, 44)
ARC_START = (61, 220, 151)  # green
ARC_END = (255, 181, 71)  # amber
TRACK_ON_DARK = (255, 255, 255, 52)
TRACK_ON_ANY = (128, 128, 128, 110)
FILL = 0.70  # how much of the ring is drawn
FONT_BOLD = r"C:\Windows\Fonts\seguisb.ttf"
FONT_REG = r"C:\Windows\Fonts\segoeui.ttf"


def lerp(a, b, t):
    return tuple(round(x + (y - x) * t) for x, y in zip(a, b))


def gradient(w, h, top, bottom):
    img = Image.new("RGBA", (w, h))
    d = ImageDraw.Draw(img)
    for y in range(h):
        d.line([(0, y), (w, y)], fill=lerp(top, bottom, y / max(1, h - 1)) + (255,))
    return img


def ring(img, cx, cy, r, width, track):
    """Track circle + gradient arc from 12 o'clock clockwise with round caps, blended onto img."""
    layer = Image.new("RGBA", img.size, (0, 0, 0, 0))
    draw = ImageDraw.Draw(layer)
    box = [cx - r, cy - r, cx + r, cy + r]
    draw.ellipse(box, outline=track, width=width)
    steps = 120
    sweep = 360 * FILL
    for i in range(steps):
        a0 = -90 + sweep * i / steps
        a1 = -90 + sweep * (i + 1) / steps + 0.6
        draw.arc(box, a0, a1, fill=lerp(ARC_START, ARC_END, i / (steps - 1)) + (255,), width=width)
    half = width / 2
    for ang, col in ((-90, ARC_START), (-90 + sweep, ARC_END)):  # round caps
        x = cx + (r - half) * math.cos(math.radians(ang))
        y = cy + (r - half) * math.sin(math.radians(ang))
        draw.ellipse([x - half, y - half, x + half, y + half], fill=col + (255,))
    img.alpha_composite(layer)


def glyph(size, plated=True):
    """The icon at size x size. plated: navy rounded square; unplated: ring only (taskbar/Start)."""
    s = size * SS
    img = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    if plated:
        margin = round(s * (0.06 if size <= 32 else 0.04))
        side = s - 2 * margin
        mask = Image.new("L", (s, s), 0)
        ImageDraw.Draw(mask).rounded_rectangle([margin, margin, s - margin - 1, s - margin - 1],
                                               radius=round(side * 0.22), fill=255)
        img.paste(gradient(s, s, BG_TOP, BG_BOTTOM), (0, 0), mask)
        r = side * 0.33
        width = max(SS * 2, round(side * (0.15 if size <= 32 else 0.12)))
        track = TRACK_ON_DARK
    else:
        r = s * 0.40
        width = max(SS * 2, round(s * 0.17))
        track = TRACK_ON_ANY
    ring(img, s / 2, s / 2, round(r + width / 2), width, track)
    return img.resize((size, size), Image.LANCZOS)


def tile(w, h, icon_frac=0.6, plated=True):
    """Icon centered on a transparent w x h canvas (tiles, splash screen)."""
    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    side = round(min(w, h) * icon_frac)
    g = glyph(side, plated)
    img.alpha_composite(g, ((w - side) // 2, (h - side) // 2))
    return img


def save(img, *parts):
    path = os.path.join(*parts)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    img.save(path, optimize=True)


def write_ico(path):
    frames = []
    for px in (16, 20, 24, 32, 40, 48, 64, 256):
        buf = io.BytesIO()
        glyph(px, plated=True).save(buf, format="PNG")
        frames.append((px, buf.getvalue()))
    header = struct.pack("<HHH", 0, 1, len(frames))
    offset = 6 + 16 * len(frames)
    entries, blobs = b"", b""
    for px, data in frames:
        dim = 0 if px >= 256 else px
        entries += struct.pack("<BBBBHHII", dim, dim, 0, 0, 1, 32, len(data), offset)
        offset += len(data)
        blobs += data
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(header + entries + blobs)


def package_assets():
    scales = (100, 125, 150, 200, 400)
    # name: (base width, base height, icon fraction, plated)
    specs = {
        "Square150x150Logo": (150, 150, 0.66, True),
        "Square310x310Logo": (310, 310, 0.66, True),
        "Wide310x150Logo": (310, 150, 0.66, True),
        "Square44x44Logo": (44, 44, 1.0, True),
        "StoreLogo": (50, 50, 1.0, True),
        "SplashScreen": (620, 300, 0.5, True),
    }
    for name, (w, h, frac, plated) in specs.items():
        for sc in scales:
            img = tile(round(w * sc / 100), round(h * sc / 100), frac, plated)
            save(img, ASSETS, f"{name}.scale-{sc}.png")
        save(tile(w, h, frac, plated), ASSETS, f"{name}.png")
    for px in (16, 24, 32, 48, 256):
        save(glyph(px, plated=True), ASSETS, f"Square44x44Logo.targetsize-{px}.png")
        save(glyph(px, plated=False), ASSETS, f"Square44x44Logo.targetsize-{px}_altform-unplated.png")


def font(path, size):
    return ImageFont.truetype(path, size)


def centered_text(draw, y, text, fnt, fill, width):
    w = draw.textlength(text, font=fnt)
    draw.text(((width - w) / 2, y), text, font=fnt, fill=fill)


def store_art(name, tagline):
    # 01 Poster 2:3 (1440x2160): icon, name, tagline.
    w, h = 1440, 2160
    img = gradient(w, h, BG_TOP, BG_BOTTOM)
    g = glyph(720, plated=False)
    img.alpha_composite(g, ((w - 720) // 2, 520))
    d = ImageDraw.Draw(img)
    centered_text(d, 1380, name, font(FONT_BOLD, 150), (255, 255, 255), w)
    centered_text(d, 1590, tagline, font(FONT_REG, 64), (200, 212, 235), w)
    save(img.convert("RGB"), MSIX, "01_Poster_2x3_1440x2160.png")

    # 02 Box art 1:1 (2160x2160): icon + name.
    w = h = 2160
    img = gradient(w, h, BG_TOP, BG_BOTTOM)
    img.alpha_composite(glyph(1000, plated=False), ((w - 1000) // 2, 420))
    d = ImageDraw.Draw(img)
    centered_text(d, 1560, name, font(FONT_BOLD, 190), (255, 255, 255), w)
    save(img.convert("RGB"), MSIX, "02_BoxArt_1x1_2160x2160.png")

    # 03-05 Store icons: the plated icon, full bleed (no transparent margin).
    for px, fname in ((300, "03_AppTileIcon_300x300.png"), (150, "04_StoreIcon_150x150.png"),
                      (71, "05_StoreIcon_71x71.png")):
        s = px * SS
        img = gradient(s, s, BG_TOP, BG_BOTTOM)
        r, width = s * 0.30, round(s * 0.11)
        ring(img, s / 2, s / 2, round(r + width / 2), width, TRACK_ON_DARK)
        save(img.resize((px, px), Image.LANCZOS).convert("RGB"), MSIX, fname)

    # 06 Super hero art 16:9 (1920x1080): no text (the Store draws the title over it).
    w, h = 1920, 1080
    img = gradient(w, h, BG_TOP, BG_BOTTOM)
    glow = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    ImageDraw.Draw(glow).ellipse([1060, 140, 1860, 940], fill=(61, 220, 151, 60))
    img.alpha_composite(glow.filter(ImageFilter.GaussianBlur(120)))
    img.alpha_composite(glyph(760, plated=False), (1080, 160))
    save(img.convert("RGB"), MSIX, "06_Store_Hero_Background_1920x1080.png")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--name", default="AIUsageMeter")
    ap.add_argument("--tagline", default="AI CLI limits at a glance")
    a = ap.parse_args()
    write_ico(os.path.join(RES, "aum.ico"))
    package_assets()
    store_art(a.name, a.tagline)
    print("icons and Store art written under", WIN)


if __name__ == "__main__":
    main()
