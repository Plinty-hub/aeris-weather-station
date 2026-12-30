"""Compose docs/gallery.png from the real ESP32 framebuffer captures.

Run tools/capture_hardware.py (AERIS_DEMO_BUILD) first if artifacts/hardware is empty.
"""
from __future__ import annotations

from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "artifacts" / "hardware"
SHOTS = ROOT / "docs" / "screenshots"
SHOTS.mkdir(parents=True, exist_ok=True)

# Names in the gallery -> captured PNGs (already 2x nearest-neighbour).
pages = {
    "today.png": "page0_2x.png",
    "hourly.png": "page1_2x.png",
    "seven-day.png": "page2_2x.png",
    "air.png": "page3_2x.png",
    "settings.png": "page4_2x.png",
    "portal.png": "onboarding/portal_2x.png",
}
for dst, src in pages.items():
    (SHOTS / dst).write_bytes((SRC / src).read_bytes())
for name in ("boot", "loading", "error"):
    (SHOTS / f"{name}.png").write_bytes((SRC / "onboarding" / f"{name}_2x.png").read_bytes())
# A hardware-rendered still of the repaired overcast orb, and a stepping sheet.
Image.open(SRC / "variants" / "variant02.png").resize((640, 480), Image.Resampling.NEAREST).save(SHOTS / "overcast-fixed.png")
(SHOTS / "overcast-animation-frames.png").write_bytes((SRC / "orb-animation-v2" / "orb_animation_v2_montage.png").read_bytes())
(SHOTS / "air-aqi-cases.png").write_bytes((SRC / "air-cases" / "aqi_cases_montage.png").read_bytes())

W, H = 2220, 1466
margin, gap, tile_w, tile_h, label_h, row_gap, header, cols = 75, 45, 640, 480, 88, 42, 208, 3
bg = Image.new("RGB", (W, H), (5, 14, 24))
pix = bg.load()
for y in range(H):
    t = y / (H - 1)
    c = (int(5 + (10 - 5) * t), int(14 + (25 - 14) * t), int(24 + (39 - 24) * t))
    for x in range(W):
        pix[x, y] = c
glow = Image.new("RGB", (W, H), (0, 0, 0))
ImageDraw.Draw(glow).ellipse((margin - 110, -140, 760, 260), fill=(28, 53, 79))
glow = glow.filter(ImageFilter.GaussianBlur(100))
bg = Image.blend(bg, glow, 0.38).convert("RGB")
d = ImageDraw.Draw(bg)


def font(name: str, size: int, weight: int | None = None):
    f = ImageFont.truetype(str(ROOT / "assets" / "fonts-src" / name), size)
    if weight:
        f.set_variation_by_axes([weight])
    return f


f_title = font("Outfit-Variable.ttf", 74, 650)
f_small = font("Manrope-Variable.ttf", 20, 600)
f_label = font("Manrope-Variable.ttf", 21, 650)
f_desc = font("Manrope-Variable.ttf", 19, 500)
f_num = font("Outfit-Variable.ttf", 20, 600)
cx, cy = 108, 99
d.ellipse((cx - 34, cy - 34, cx + 34, cy + 34), outline=(244, 202, 108), width=4)
d.ellipse((cx - 10, cy - 10, cx + 10, cy + 10), fill=(244, 202, 108))
d.ellipse((cx + 23, cy - 31, cx + 35, cy - 19), fill=(193, 233, 247))
d.text((160, 54), "AERIS", font=f_title, fill=(242, 248, 253))
d.text((W - margin - 7, 90), "A TACTILE WEATHER STATION FOR ESP32", font=f_small, fill=(255, 209, 102), anchor="ra")
d.line((margin, 154, W - margin, 154), fill=(31, 55, 74), width=2)
tiles = [
    ("today.png", "01 / TODAY", "Conditions at a glance"),
    ("hourly.png", "02 / HOURLY", "Drag the curve to explore"),
    ("seven-day.png", "03 / 7 DAYS", "Temperature range bars"),
    ("air.png", "04 / AIR", "European AQI and pollutants"),
    ("settings.png", "05 / SETTINGS", "Units, clock, brightness, touch"),
    ("portal.png", "06 / SETUP", "Wi-Fi and city from any phone"),
]
for i, (fn, num, desc) in enumerate(tiles):
    row, col = divmod(i, 3)
    x = margin + col * (tile_w + gap)
    y = header + row * (tile_h + label_h + row_gap)
    # Drop shadow + thin rim outside the actual framebuffer.
    shadow = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    ImageDraw.Draw(shadow).rounded_rectangle((x - 4, y - 4, x + tile_w + 3, y + tile_h + 3), radius=22, fill=(0, 0, 0, 180))
    shadow = shadow.filter(ImageFilter.GaussianBlur(14))
    bg = Image.alpha_composite(bg.convert("RGBA"), shadow).convert("RGB")
    d = ImageDraw.Draw(bg)
    d.rounded_rectangle((x - 3, y - 3, x + tile_w + 2, y + tile_h + 2), radius=15, fill=(27, 52, 73))
    bg.paste(Image.open(SHOTS / fn).convert("RGB"), (x, y))
    d.text((x + 4, y + tile_h + 17), num, font=f_num, fill=(255, 209, 102))
    nw = d.textlength(num, font=f_num)
    d.text((x + 8 + nw + 8, y + tile_h + 18), desc, font=f_label, fill=(208, 225, 238))
d.text((margin, H - 43), "Captured from the ESP32 framebuffer  /  320 x 240 pixels  /  no API key required", font=f_desc, fill=(121, 150, 174))
d.text((W - margin, H - 43), "AERIS 1.0.2", font=f_label, fill=(223, 235, 244), anchor="ra")
bg.save(ROOT / "docs" / "gallery.png", optimize=True)
print("gallery", bg.size, (ROOT / "docs" / "gallery.png").stat().st_size)
