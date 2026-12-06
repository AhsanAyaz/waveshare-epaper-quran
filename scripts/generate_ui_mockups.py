#!/usr/bin/env python3
"""Generate pixel-accurate 200x200 1-bit e-paper UI mockups (5 distinct styles, Idle + Playing)."""

import json
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
FONT_AR = ROOT / "assets" / "Amiri-Bold.ttf"
API_JSON = ROOT / "assets" / "surahs_api.json"
OUT_SHEET = ROOT / "assets" / "ui_mockups_sheet.png"

PAPER = (242, 241, 234)  # Realistic warm e-ink paper white
INK = (22, 23, 24)       # Realistic matte e-ink charcoal black


def clean_surah_name(raw_name: str) -> str:
    s = raw_name.strip()
    for prefix in ("سُورَةُ ", "سُورَة ", "سورة "):
        if s.startswith(prefix):
            s = s[len(prefix):].strip()
            break
    while s and s[-1] in ("\u0650", "\u064D"):
        s = s[:-1]
    s = s.replace("\u0671", "\u0627").replace("\u06e1", "\u0652")
    return s


def render_1bit(text: str, max_w: int, max_h: int, start_size: int, rtl: bool = True, thresh: int = 120) -> Image.Image:
    size = start_size
    while size >= 10:
        font = ImageFont.truetype(str(FONT_AR), size)
        canvas = Image.new("L", (max_w * 3, max_h * 3), 0)
        draw = ImageDraw.Draw(canvas)
        kw = {"direction": "rtl", "language": "ar"} if rtl else {}
        draw.text((max_w * 3 // 2, max_h * 3 // 2), text, fill=255, font=font, anchor="mm", **kw)
        bw = canvas.point(lambda p: 255 if p >= thresh else 0, mode="L")
        bbox = bw.getbbox()
        if bbox is None:
            return Image.new("L", (4, 4), 0)
        w, h = bbox[2] - bbox[0], bbox[3] - bbox[1]
        if w <= max_w and h <= max_h:
            return bw.crop(bbox)
        size -= 2
    return bw.crop(bbox)


def stamp(img: Image.Image, mask: Image.Image, cx: int, cy: int, color=INK, align="center"):
    if align == "center":
        x, y = cx - mask.width // 2, cy - mask.height // 2
    elif align == "left":
        x, y = cx, cy - mask.height // 2
    elif align == "right":
        x, y = cx - mask.width, cy - mask.height // 2
    else:
        x, y = cx, cy
    img.paste(color, (x, y), mask)


def draw_battery(dr: ImageDraw.ImageDraw, x: int, y: int, pct: int = 85, color=INK, bg=PAPER):
    dr.rectangle([x, y, x + 21, y + 10], outline=color, width=1)
    dr.rectangle([x + 22, y + 3, x + 23, y + 7], fill=color)
    w = max(1, min(17, round(17 * pct / 100)))
    dr.rectangle([x + 2, y + 2, x + 2 + w, y + 8], fill=color)


def draw_wifi_icon(dr: ImageDraw.ImageDraw, cx: int, cy: int, color=INK):
    # Crisp 1-bit Wi-Fi arcs + dot
    dr.rectangle([cx - 1, cy + 3, cx + 1, cy + 5], fill=color)
    dr.arc([cx - 5, cy - 1, cx + 5, cy + 9], 220, 320, fill=color, width=1)
    dr.arc([cx - 8, cy - 4, cx + 8, cy + 12], 220, 320, fill=color, width=1)


def draw_play_tri(dr: ImageDraw.ImageDraw, x: int, cy: int, h: int, color=INK):
    half = h // 2
    dr.polygon([(x, cy - half), (x, cy + half), (x + h - 1, cy)], fill=color)


def draw_pause_bars(dr: ImageDraw.ImageDraw, x: int, cy: int, h: int, color=INK):
    half = h // 2
    dr.rectangle([x, cy - half, x + 3, cy + half], fill=color)
    dr.rectangle([x + 6, cy - half, x + 9, cy + half], fill=color)


def draw_eq_bars(dr: ImageDraw.ImageDraw, x: int, cy: int, color=INK):
    heights = [5, 11, 7, 13, 6]
    for i, h in enumerate(heights):
        xx = x + i * 4
        dr.rectangle([xx, cy - h // 2, xx + 2, cy + h // 2], fill=color)


def draw_oct_badge(dr: ImageDraw.ImageDraw, cx: int, cy: int, r: int, outline=INK, fill=None):
    k = int(r * 0.44)
    pts = [
        (cx - k, cy - r), (cx + k, cy - r),
        (cx + r, cy - k), (cx + r, cy + k),
        (cx + k, cy + r), (cx - k, cy + r),
        (cx - r, cy + k), (cx - r, cy - k),
    ]
    dr.polygon(pts, fill=fill, outline=outline)


def draw_corner_ornament(dr: ImageDraw.ImageDraw, x: int, y: int, dx: int, dy: int, color=INK):
    # Clean compact geometric Mushaf corner motif
    dr.line([(x, y), (x + dx * 8, y)], fill=color, width=1)
    dr.line([(x, y), (x, y + dy * 8)], fill=color, width=1)
    x0, x1 = sorted((x + dx * 2, x + dx * 4))
    y0, y1 = sorted((y + dy * 2, y + dy * 4))
    dr.rectangle([x0, y0, x1, y1], fill=color)


# ============================================================
# 5 DISTINCT 200x200 1-BIT E-PAPER UI DESIGNS
# ============================================================

def design_1_mushaf(surah: dict, playing: bool) -> Image.Image:
    """Option 1: Classic Mushaf Frame"""
    im = Image.new("RGB", (200, 200), PAPER)
    dr = ImageDraw.Draw(im)

    # Outer double frame + Islamic corner motifs
    dr.rectangle([3, 3, 196, 196], outline=INK, width=2)
    dr.rectangle([7, 7, 192, 192], outline=INK, width=1)
    draw_corner_ornament(dr, 10, 10, 1, 1)
    draw_corner_ornament(dr, 189, 10, -1, 1)
    draw_corner_ornament(dr, 10, 189, 1, -1)
    draw_corner_ornament(dr, 189, 189, -1, -1)

    # Top-left Makki/Madani, Top-right WiFi + Battery (clear of corners)
    mk = render_1bit("مكية" if surah["meccan"] else "مدنية", 56, 22, 19, thresh=105)
    stamp(im, mk, 22, 24, INK, "left")
    draw_wifi_icon(dr, 140, 23, INK)
    draw_battery(dr, 154, 19, 85, INK)

    # Center octagonal medallion with Surah number
    draw_oct_badge(dr, 100, 48, 22, outline=INK, fill=None)
    draw_oct_badge(dr, 100, 48, 18, outline=INK, fill=None)
    num = render_1bit(str(surah["num"]), 28, 26, 24, rtl=False)
    stamp(im, num, 100, 48, INK)

    # Side decorative lines flanking medallion
    dr.line([(20, 48), (72, 48)], fill=INK, width=1)
    dr.line([(128, 48), (180, 48)], fill=INK, width=1)

    # Huge Arabic Surah Name
    name = render_1bit(surah["ar"], 172, 62, 48)
    stamp(im, name, 100, 108, INK)

    # Subtle lower rule
    dr.line([(18, 148), (182, 148)], fill=INK, width=1)

    # Bottom bar: Ayah count left | Audio button right
    ay_num = render_1bit(str(surah["ayahs"]), 40, 22, 22, rtl=False)
    ay_lbl = render_1bit("آيات" if surah["ayahs"] <= 10 else "آية", 46, 22, 19, thresh=105)
    tot_w = ay_num.width + 5 + ay_lbl.width
    ax = 55 - tot_w // 2
    stamp(im, ay_num, ax, 169, INK, "left")
    stamp(im, ay_lbl, ax + ay_num.width + 5, 169, INK, "left")

    dr.line([(98, 155), (98, 182)], fill=INK, width=1)

    if playing:
        dr.rounded_rectangle([105, 156, 183, 182], radius=5, fill=INK)
        draw_pause_bars(dr, 112, 169, 10, PAPER)
        lbl = render_1bit("إيقاف", 50, 20, 18, thresh=95)
        stamp(im, lbl, 154, 169, PAPER)
    else:
        dr.rounded_rectangle([105, 156, 183, 182], radius=5, outline=INK, width=1)
        draw_play_tri(dr, 114, 169, 10, INK)
        lbl = render_1bit("تشغيل", 50, 20, 18, thresh=105)
        stamp(im, lbl, 154, 169, INK)

    return im


def design_2_dark_header(surah: dict, playing: bool) -> Image.Image:
    """Option 2: Dark Header Modern (Braun / Industrial)"""
    im = Image.new("RGB", (200, 200), PAPER)
    dr = ImageDraw.Draw(im)

    # Solid black top header
    dr.rectangle([0, 0, 199, 46], fill=INK)
    num_str = f"{surah['num']:02d}"
    num = render_1bit(num_str, 58, 34, 34, rtl=False)
    stamp(im, num, 14, 23, PAPER, "left")

    mk = render_1bit("مكية" if surah["meccan"] else "مدنية", 58, 24, 20, thresh=95)
    stamp(im, mk, 98, 23, PAPER)

    draw_wifi_icon(dr, 148, 22, PAPER)
    draw_battery(dr, 164, 18, 85, PAPER, INK)

    # Pure bright white body with massive Surah name + subtle transliteration
    name = render_1bit(surah["ar"], 182, 68, 52)
    stamp(im, name, 100, 96, INK)

    eng = render_1bit(surah["en"], 160, 18, 16, rtl=False, thresh=105)
    stamp(im, eng, 100, 140, INK)

    # Bottom tactile bar
    dr.line([(0, 158), (199, 158)], fill=INK, width=2)
    if playing:
        dr.rectangle([0, 159, 199, 199], fill=INK)
        draw_eq_bars(dr, 14, 179, PAPER)
        lbl = render_1bit("جاري التشغيل", 116, 24, 20, thresh=95)
        stamp(im, lbl, 102, 179, PAPER)
        draw_pause_bars(dr, 174, 179, 12, PAPER)
    else:
        ay_num = render_1bit(str(surah["ayahs"]), 42, 24, 24, rtl=False)
        ay_lbl = render_1bit("آيات" if surah["ayahs"] <= 10 else "آية", 48, 24, 20, thresh=105)
        stamp(im, ay_num, 14, 179, INK, "left")
        stamp(im, ay_lbl, 14 + ay_num.width + 6, 179, INK, "left")

        dr.rounded_rectangle([110, 165, 192, 193], radius=5, fill=INK)
        draw_play_tri(dr, 120, 179, 10, PAPER)
        lbl = render_1bit("تشغيل", 52, 20, 18, thresh=95)
        stamp(im, lbl, 162, 179, PAPER)

    return im


def design_3_editorial(surah: dict, playing: bool) -> Image.Image:
    """Option 3: Bold Split Grid (High-Impact Numbers)"""
    im = Image.new("RGB", (200, 200), PAPER)
    dr = ImageDraw.Draw(im)

    # Top-left giant black number tile
    dr.rectangle([8, 8, 72, 68], fill=INK)
    num = render_1bit(str(surah["num"]), 56, 46, 44, rtl=False)
    stamp(im, num, 40, 38, PAPER)

    # Top-right stacked metadata grid
    dr.rectangle([78, 8, 191, 68], outline=INK, width=1)
    dr.line([(78, 34), (191, 34)], fill=INK, width=1)
    # Upper cell: Makki + WiFi + Battery
    mk = render_1bit("مكية" if surah["meccan"] else "مدنية", 52, 20, 18, thresh=105)
    stamp(im, mk, 86, 21, INK, "left")
    draw_wifi_icon(dr, 144, 20, INK)
    draw_battery(dr, 160, 16, 85, INK)
    # Lower cell: Ayahs bold
    ay_num = render_1bit(str(surah["ayahs"]), 42, 22, 22, rtl=False)
    ay_lbl = render_1bit("آيات" if surah["ayahs"] <= 10 else "آية", 48, 22, 19, thresh=105)
    tot = ay_num.width + 6 + ay_lbl.width
    ax = 135 - tot // 2
    stamp(im, ay_num, ax, 51, INK, "left")
    stamp(im, ay_lbl, ax + ay_num.width + 6, 51, INK, "left")

    # Middle hero Arabic Surah name
    name = render_1bit(surah["ar"], 184, 72, 54)
    stamp(im, name, 100, 114, INK)

    # Full-width bottom pill button
    if playing:
        dr.rounded_rectangle([8, 158, 191, 191], radius=8, fill=INK)
        draw_pause_bars(dr, 22, 174, 12, PAPER)
        lbl = render_1bit("جاري التشغيل", 112, 24, 20, thresh=95)
        stamp(im, lbl, 102, 174, PAPER)
        draw_eq_bars(dr, 164, 174, PAPER)
    else:
        dr.rounded_rectangle([8, 158, 191, 191], radius=8, outline=INK, width=2)
        draw_play_tri(dr, 46, 174, 12, INK)
        lbl = render_1bit("تشغيل السورة", 112, 24, 19, thresh=105)
        stamp(im, lbl, 116, 174, INK)

    return im


def design_4_kid_player(surah: dict, playing: bool) -> Image.Image:
    """Option 4: Kid-Friendly Pocket Audio Player"""
    im = Image.new("RGB", (200, 200), PAPER)
    dr = ImageDraw.Draw(im)

    # Thick friendly rounded outer card
    dr.rounded_rectangle([4, 4, 195, 195], radius=14, outline=INK, width=2)

    # Clean top bar: "1 / 114" on left, WiFi + Battery on right
    frac = render_1bit(f"{surah['num']} / 114", 72, 18, 16, rtl=False)
    stamp(im, frac, 16, 20, INK, "left")
    draw_wifi_icon(dr, 144, 19, INK)
    draw_battery(dr, 160, 15, 85, INK)
    dr.line([(12, 34), (187, 34)], fill=INK, width=1)

    # Big Arabic name + left/right chevrons indicating navigation
    name = render_1bit(surah["ar"], 156, 62, 48)
    stamp(im, name, 100, 74, INK)
    # Subtle side chevrons
    dr.line([(16, 68), (11, 74), (16, 80)], fill=INK, width=2)
    dr.line([(183, 68), (188, 74), (183, 80)], fill=INK, width=2)

    # Combined info pill: "مكية • 7 آيات"
    dr.rounded_rectangle([26, 109, 173, 135], radius=13, outline=INK, width=1)
    mk = render_1bit("مكية" if surah["meccan"] else "مدنية", 48, 20, 18, thresh=105)
    ay_num = render_1bit(str(surah["ayahs"]), 34, 20, 18, rtl=False)
    ay_lbl = render_1bit("آيات" if surah["ayahs"] <= 10 else "آية", 44, 20, 18, thresh=105)
    stamp(im, ay_num, 40, 122, INK, "left")
    stamp(im, ay_lbl, 40 + ay_num.width + 5, 122, INK, "left")
    dr.ellipse([108, 120, 112, 124], fill=INK)
    stamp(im, mk, 161, 122, INK, "right")

    # Big centered circular Play / Pause button!
    cx, cy, r = 100, 166, 22
    if playing:
        dr.ellipse([cx - r, cy - r, cx + r, cy + r], fill=INK)
        draw_pause_bars(dr, cx - 5, cy, 14, PAPER)
        # Flanking soundwaves!
        draw_eq_bars(dr, 44, cy, INK)
        draw_eq_bars(dr, 136, cy, INK)
    else:
        dr.ellipse([cx - r, cy - r, cx + r, cy + r], outline=INK, width=2)
        draw_play_tri(dr, cx - 5, cy, 16, INK)

    return im


def design_5_zen(surah: dict, playing: bool) -> Image.Image:
    """Option 5: Ultra-Clean Zen Paper (Kindle Minimalist)"""
    im = Image.new("RGB", (200, 200), PAPER)
    dr = ImageDraw.Draw(im)

    # Quiet top metadata (no boxes, no borders)
    num = render_1bit(f"{surah['num']:02d} / 114", 70, 18, 17, rtl=False)
    stamp(im, num, 12, 16, INK, "left")
    draw_wifi_icon(dr, 148, 15, INK)
    draw_battery(dr, 164, 11, 85, INK)

    # Massive airy Arabic Surah name centered in generous whitespace
    name = render_1bit(surah["ar"], 186, 76, 58)
    stamp(im, name, 100, 86, INK)

    # Quiet centered metadata line below name
    mk = render_1bit("مكية" if surah["meccan"] else "مدنية", 52, 20, 18, thresh=105)
    ay_num = render_1bit(str(surah["ayahs"]), 36, 20, 18, rtl=False)
    ay_lbl = render_1bit("آيات" if surah["ayahs"] <= 10 else "آية", 44, 20, 18, thresh=105)
    total = ay_num.width + 5 + ay_lbl.width + 18 + mk.width
    sx = 100 - total // 2
    stamp(im, ay_num, sx, 138, INK, "left")
    stamp(im, ay_lbl, sx + ay_num.width + 5, 138, INK, "left")
    dot_x = sx + ay_num.width + 5 + ay_lbl.width + 8
    dr.ellipse([dot_x, 136, dot_x + 3, 139], fill=INK)
    stamp(im, mk, dot_x + 10, 138, INK, "left")

    # Minimal floating bottom playback strip
    if playing:
        dr.rounded_rectangle([20, 161, 180, 189], radius=14, fill=INK)
        draw_pause_bars(dr, 34, 175, 10, PAPER)
        lbl = render_1bit("مشاري العفاسي", 116, 22, 18, thresh=95)
        stamp(im, lbl, 112, 175, PAPER)
    else:
        dr.line([(44, 159), (156, 159)], fill=INK, width=1)
        draw_play_tri(dr, 36, 176, 10, INK)
        lbl = render_1bit("مشاري العفاسي", 120, 22, 18, thresh=105)
        stamp(im, lbl, 112, 176, INK)

    return im


def main():
    data = json.loads(API_JSON.read_text(encoding="utf-8"))["data"]
    s1 = data[0]   # Al-Fatihah
    s67 = data[66] # Al-Mulk

    sample_idle = {
        "num": s1["number"],
        "ayahs": s1["numberOfAyahs"],
        "meccan": s1["revelationType"] == "Meccan",
        "ar": clean_surah_name(s1["name"]),
        "en": s1["englishName"],
    }
    sample_play = {
        "num": s67["number"],
        "ayahs": s67["numberOfAyahs"],
        "meccan": s67["revelationType"] == "Meccan",
        "ar": clean_surah_name(s67["name"]),
        "en": s67["englishName"],
    }

    designs = [
        ("1. Classic Mushaf Frame", "Traditional ornamental corners + octagonal number medallion", design_1_mushaf),
        ("2. Dark Header Modern",   "High-contrast black header + clean white Arabic card + full play bar", design_2_dark_header),
        ("3. Bold Split Grid",      "Oversized Surah number tile + structured info grid + big button", design_3_editorial),
        ("4. Kid Pocket Player",    "Rounded friendly card + nav arrows + big circular Play/Pause", design_4_kid_player),
        ("5. Ultra-Clean Zen",      "Pure Kindle-like typography on open paper + reciter label", design_5_zen),
    ]

    # Build a crisp high-res sheet: 5 rows x 2 states (Idle + Playing), 2x nearest-neighbor scaled (400x400 each!)
    scale = 2
    card_px = 200 * scale  # 400px
    bezel = 14
    frame_w = card_px + bezel * 2
    row_h = frame_w + 58
    margin_x = 36
    gap_x = 36
    header_h = 74
    sheet_w = margin_x * 2 + frame_w * 2 + gap_x
    sheet_h = header_h + row_h * len(designs) + 24

    sheet = Image.new("RGB", (sheet_w, sheet_h), (235, 236, 239))
    dr = ImageDraw.Draw(sheet)

    font_title = ImageFont.truetype(str(FONT_AR), 28)
    font_sub = ImageFont.truetype(str(FONT_AR), 17)
    font_lbl = ImageFont.truetype(str(FONT_AR), 21)

    dr.text((margin_x, 16), "Waveshare 1.54\" E-Paper (200x200 1-Bit) UI Options", fill=(20, 22, 26), font=font_title)
    dr.text((margin_x, 48), "Left: Idle (Surah 1)    |    Right: Playing (Surah 67)    |    Exact 1-bit pixel resolution (2x zoom)", fill=(90, 95, 105), font=font_sub)

    for idx, (title, desc, fn) in enumerate(designs):
        y0 = header_h + idx * row_h
        dr.text((margin_x, y0), title, fill=(18, 20, 24), font=font_lbl)
        dr.text((margin_x + 265, y0 + 4), desc, fill=(95, 100, 110), font=font_sub)

        for col, (sample, playing) in enumerate([(sample_idle, False), (sample_play, True)]):
            epd_img = fn(sample, playing)
            zoomed = epd_img.resize((card_px, card_px), Image.Resampling.NEAREST)
            fx = margin_x + col * (frame_w + gap_x)
            fy = y0 + 32
            # Sleek matte white/light-gray Waveshare case bezel with dark inner recess
            dr.rounded_rectangle([fx, fy, fx + frame_w - 1, fy + frame_w - 1], radius=16, fill=(250, 250, 252), outline=(195, 198, 205), width=2)
            dr.rectangle([fx + bezel - 2, fy + bezel - 2, fx + bezel + card_px + 1, fy + bezel + card_px + 1], fill=(50, 52, 56))
            sheet.paste(zoomed, (fx + bezel, fy + bezel))

    OUT_SHEET.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(OUT_SHEET)
    print(f"Saved {OUT_SHEET} ({sheet.size[0]}x{sheet.size[1]})")


if __name__ == "__main__":
    main()
