#!/usr/bin/env python3
"""Generate crisp 1-bit e-paper Arabic assets for the Hybrid Classic Mushaf + Big Play/Pause UI (200x200)."""

import json
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
FONT_PATH = ROOT / "assets" / "Amiri-Bold.ttf"
API_JSON = ROOT / "assets" / "surahs_api.json"
OUT_HEADER = ROOT / "include" / "arabic_epd_assets.h"
PREVIEW_PNG = ROOT / "assets" / "epd_preview.png"


def clean_surah_name(raw_name: str) -> str:
    s = raw_name.strip()
    for prefix in ("سُورَةُ ", "سُورَة ", "سورة "):
        if s.startswith(prefix):
            s = s[len(prefix):].strip()
            break
    while s and s[-1] in ("\u0650", "\u064D"):
        s = s[:-1]
    s = s.replace("\u0671", "\u0627")
    s = s.replace("\u06e1", "\u0652")
    return s


def render_1bit(text: str, max_w: int, max_h: int, start_size: int, rtl: bool = True, thresh: int = 115) -> Image.Image:
    size = start_size
    while size >= 10:
        font = ImageFont.truetype(str(FONT_PATH), size)
        canvas = Image.new("L", (max_w * 3, max_h * 3), 0)
        draw = ImageDraw.Draw(canvas)
        kw = {"direction": "rtl", "language": "ar"} if rtl else {}
        draw.text(
            (max_w * 3 // 2, max_h * 3 // 2),
            text,
            fill=255,
            font=font,
            anchor="mm",
            **kw,
        )
        bw = canvas.point(lambda p: 255 if p >= thresh else 0, mode="L")
        bbox = bw.getbbox()
        if bbox is None:
            return Image.new("L", (6, 2), 0)
        w = bbox[2] - bbox[0]
        h = bbox[3] - bbox[1]
        if w <= max_w and h <= max_h:
            return bw.crop(bbox)
        size -= 2
    raise RuntimeError(f"Could not fit: {text}")


def pack_1bit(img: Image.Image) -> bytes:
    w, h = img.size
    row_bytes = (w + 7) // 8
    px = img.tobytes()
    out = bytearray(row_bytes * h)
    for y in range(h):
        row_off = y * row_bytes
        px_off = y * w
        for x in range(w):
            if px[px_off + x]:
                out[row_off + (x >> 3)] |= 0x80 >> (x & 7)
    return bytes(out)


def draw_preview_sheet(surah_imgs, ui_map, num_digits, sm_digits):
    """Render a 4-panel pixel-accurate preview (Idle, Playing, Paused 3-digit, Power-Off Cover)."""
    PAPER = (242, 241, 234)
    INK = (22, 23, 24)

    def stamp(im, mask, cx, cy, color=INK, align="center"):
        if align == "center":
            x, y = cx - mask.width // 2, cy - mask.height // 2
        elif align == "left":
            x, y = cx, cy - mask.height // 2
        else:
            x, y = cx - mask.width, cy - mask.height // 2
        im.paste(color, (x, y), mask)

    def measure_num(n, digs, gap=2):
        s = str(n)
        return sum(digs[int(c)].width for c in s) + gap * (len(s) - 1)

    def draw_num(im, n, x, cy, digs, gap=2, color=INK):
        cx = x
        for c in str(n):
            d = digs[int(c)]
            im.paste(color, (cx, cy - d.height // 2), d)
            cx += d.width + gap

    def draw_frame(dr):
        dr.rectangle([3, 3, 196, 196], outline=INK, width=2)
        dr.rectangle([7, 7, 192, 192], outline=INK, width=1)
        for x, y, dx, dy in [(10, 10, 1, 1), (189, 10, -1, 1), (10, 189, 1, -1), (189, 189, -1, -1)]:
            dr.line([(x, y), (x + dx * 8, y)], fill=INK, width=1)
            dr.line([(x, y), (x, y + dy * 8)], fill=INK, width=1)
            x0, x1 = sorted((x + dx * 2, x + dx * 4))
            y0, y1 = sorted((y + dy * 2, y + dy * 4))
            dr.rectangle([x0, y0, x1, y1], fill=INK)

    def draw_oct(dr, cx, cy, r):
        k = int(r * 0.44)
        pts = [
            (cx - k, cy - r), (cx + k, cy - r),
            (cx + r, cy - k), (cx + r, cy + k),
            (cx + k, cy + r), (cx - k, cy + r),
            (cx - r, cy + k), (cx - r, cy - k),
        ]
        dr.polygon(pts, outline=INK)

    def draw_card(idx, state):
        im = Image.new("RGB", (200, 200), PAPER)
        dr = ImageDraw.Draw(im)
        draw_frame(dr)

        if state == "OFF":
            # Power-off Mushaf Cover
            draw_oct(dr, 100, 44, 14)
            draw_oct(dr, 100, 44, 10)
            dr.line([(26, 44), (80, 44)], fill=INK, width=1)
            dr.line([(120, 44), (174, 44)], fill=INK, width=1)
            stamp(im, ui_map["LBL_QURAN_COVER"], 100, 102, INK)
            dr.line([(36, 148), (164, 148)], fill=INK, width=1)
            stamp(im, ui_map["LBL_RECITER_COVER"], 100, 168, INK)
            return im

        s, _, name_im = surah_imgs[idx]
        # Top bar: Makki/Madani left, WiFi + Battery right
        mk = ui_map["LBL_MAKKI"] if s["revelationType"] == "Meccan" else ui_map["LBL_MADANI"]
        stamp(im, mk, 22, 23, INK, "left")
        # Wi-Fi icon
        dr.rectangle([139, 25, 141, 27], fill=INK)
        dr.arc([135, 21, 145, 31], 220, 320, fill=INK, width=1)
        dr.arc([132, 18, 148, 34], 220, 320, fill=INK, width=1)
        # Battery icon
        dr.rectangle([154, 18, 175, 28], outline=INK, width=1)
        dr.rectangle([176, 21, 177, 25], fill=INK)
        dr.rectangle([156, 20, 170, 26], fill=INK)

        # Octagonal Surah number medallion (y=46, r=20)
        draw_oct(dr, 100, 46, 20)
        draw_oct(dr, 100, 46, 16)
        dr.line([(22, 46), (74, 46)], fill=INK, width=1)
        dr.line([(126, 46), (178, 46)], fill=INK, width=1)
        digs = sm_digits if s["number"] >= 100 else num_digits
        nw = measure_num(s["number"], digs, 2)
        draw_num(im, s["number"], 100 - nw // 2, 46, digs, 2, INK)

        # Huge Arabic Surah Name (y=96)
        stamp(im, name_im, 100, 96, INK)

        # Centered Ayah count right below name (y=134)
        ay = s["numberOfAyahs"]
        ay_lbl = ui_map["LBL_AYAT_PLUR"] if ay <= 10 else ui_map["LBL_AYAT_SING"]
        aw = measure_num(ay, sm_digits, 2)
        tot = aw + 5 + ay_lbl.width
        ax = 100 - tot // 2
        draw_num(im, ay, ax, 134, sm_digits, 2, INK)
        stamp(im, ay_lbl, ax + aw + 5, 134, INK, "left")
        # Subtle flanking rules beside ayah count
        dr.line([(24, 134), (ax - 8, 134)], fill=INK, width=1)
        dr.line([(ax + tot + 8, 134), (176, 134)], fill=INK, width=1)

        # Big circular Play / Pause icon button from Option 4 (cy=167, r=19)
        cx, cy, r = 100, 167, 19
        if state == "PLAYING":
            dr.ellipse([cx - r, cy - r, cx + r, cy + r], fill=INK)
            dr.rectangle([cx - 5, cy - 6, cx - 2, cy + 6], fill=PAPER)
            dr.rectangle([cx + 2, cy - 6, cx + 5, cy + 6], fill=PAPER)
            for base_x in (46, 136):
                for i, h in enumerate([5, 11, 7, 13, 6]):
                    xx = base_x + i * 4
                    dr.rectangle([xx, cy - h // 2, xx + 2, cy + h // 2], fill=INK)
        elif state == "PAUSED":
            dr.ellipse([cx - r, cy - r, cx + r, cy + r], outline=INK, width=2)
            dr.ellipse([cx - r + 4, cy - r + 4, cx + r - 4, cy + r - 4], outline=INK, width=1)
            dr.polygon([(cx - 4, cy - 6), (cx - 4, cy + 6), (cx + 7, cy)], fill=INK)
        else:
            dr.ellipse([cx - r, cy - r, cx + r, cy + r], outline=INK, width=2)
            dr.polygon([(cx - 4, cy - 7), (cx - 4, cy + 7), (cx + 8, cy)], fill=INK)
        return im

    panels = [
        ("Idle (Surah 1)", draw_card(0, "IDLE")),
        ("Playing (Surah 67)", draw_card(66, "PLAYING")),
        ("Paused (Surah 114)", draw_card(113, "PAUSED")),
        ("Power-Off Cover (Hold PWR)", draw_card(0, "OFF")),
    ]
    scale = 2
    card_px = 200 * scale
    bezel = 12
    fw = card_px + bezel * 2
    gap = 24
    mx = 24
    sheet = Image.new("RGB", (mx * 2 + fw * 2 + gap, 40 + (fw + 44) * 2), (235, 236, 239))
    dr = ImageDraw.Draw(sheet)
    ft = ImageFont.truetype(str(FONT_PATH), 20)
    for i, (label, card) in enumerate(panels):
        col, row = i % 2, i // 2
        fx = mx + col * (fw + gap)
        fy = 20 + row * (fw + 44)
        dr.text((fx + 4, fy), label, fill=(20, 22, 26), font=ft)
        fy += 28
        dr.rounded_rectangle([fx, fy, fx + fw - 1, fy + fw - 1], radius=14, fill=(250, 250, 252), outline=(195, 198, 205), width=2)
        dr.rectangle([fx + bezel - 2, fy + bezel - 2, fx + bezel + card_px + 1, fy + bezel + card_px + 1], fill=(50, 52, 56))
        sheet.paste(card.resize((card_px, card_px), Image.Resampling.NEAREST), (fx + bezel, fy + bezel))
    sheet.save(PREVIEW_PNG)
    print(f"Saved preview: {PREVIEW_PNG}")


def main():
    (ROOT / "include").mkdir(parents=True, exist_ok=True)
    (ROOT / "assets").mkdir(parents=True, exist_ok=True)

    data = json.loads(API_JSON.read_text(encoding="utf-8"))["data"]
    assert len(data) == 114
    assert sum(s["numberOfAyahs"] for s in data) == 6236

    # All 114 Surah names (full harakat, crisp 1-bit, sized cleanly for the Mushaf center band)
    surah_imgs = []
    for s in data:
        ar = clean_surah_name(s["name"])
        im = render_1bit(ar, max_w=172, max_h=50, start_size=44, thresh=115)
        surah_imgs.append((s, ar, im))

    # Crisp UI labels (clean without tiny noisy harakat) + Power-Off Mushaf cover calligraphy
    ui_specs = [
        ("LBL_MAKKI",         "مكية",               56, 22, 19, 105),
        ("LBL_MADANI",        "مدنية",              56, 22, 19, 105),
        ("LBL_AYAT_PLUR",     "آيات",               48, 20, 18, 105),
        ("LBL_AYAT_SING",     "آية",                48, 20, 18, 105),
        ("LBL_QURAN_COVER",   "القُرْآنُ الكَرِيم", 170, 56, 40, 115),
        ("LBL_RECITER_COVER", "مشاري العفاسي",     140, 22, 18, 105),
    ]
    ui_imgs = [(c, t, render_1bit(t, mw, mh, sz, True, th)) for c, t, mw, mh, sz, th in ui_specs]
    ui_map = {c: im for c, _, im in ui_imgs}

    def render_digit(ch: str, px_size: int) -> Image.Image:
        font = ImageFont.truetype(str(FONT_PATH), px_size)
        canvas = Image.new("L", (64, 64), 0)
        draw = ImageDraw.Draw(canvas)
        draw.text((32, 32), ch, fill=255, font=font, anchor="mm")
        bw = canvas.point(lambda p: 255 if p >= 115 else 0, mode="L")
        bbox = bw.getbbox()
        return bw.crop(bbox) if bbox else Image.new("L", (6, 8), 0)

    num_digits = [render_digit(str(d), 22) for d in range(10)]
    sm_digits  = [render_digit(str(d), 17) for d in range(10)]

    draw_preview_sheet(surah_imgs, ui_map, num_digits, sm_digits)

    blob = bytearray()
    surah_entries = []
    for s, ar, im in surah_imgs:
        packed = pack_1bit(im)
        off = len(blob)
        blob.extend(packed)
        surah_entries.append((s["number"], s["numberOfAyahs"], s["revelationType"] == "Meccan", im.width, im.height, off, ar))

    ui_entries = []
    for c, t, im in ui_imgs:
        packed = pack_1bit(im)
        off = len(blob)
        blob.extend(packed)
        ui_entries.append((c, im.width, im.height, off, t))

    num_digit_entries = []
    for d, im in enumerate(num_digits):
        packed = pack_1bit(im)
        off = len(blob)
        blob.extend(packed)
        num_digit_entries.append((d, im.width, im.height, off))

    sm_digit_entries = []
    for d, im in enumerate(sm_digits):
        packed = pack_1bit(im)
        off = len(blob)
        blob.extend(packed)
        sm_digit_entries.append((d, im.width, im.height, off))

    print(f"Total packed 1-bit e-paper Arabic blob: {len(blob):,} bytes ({len(blob)/1024:.1f} KB)")

    lines = [
        "#pragma once",
        "#include <stdint.h>",
        "#ifdef EPD_SIMULATOR",
        "#ifndef PROGMEM",
        "#define PROGMEM",
        "#endif",
        "#ifndef pgm_read_byte",
        "#define pgm_read_byte(addr) (*(const uint8_t*)(addr))",
        "#endif",
        "#else",
        "#include <pgmspace.h>",
        "#endif",
        "",
        "struct EpdBmp {",
        "    uint16_t width;",
        "    uint16_t height;",
        "    uint32_t offset;",
        "};",
        "",
        "struct SurahMeta {",
        "    uint8_t number;",
        "    uint16_t ayahs;",
        "    bool isMeccan;",
        "    EpdBmp nameBmp;",
        "};",
        "",
        f"static const uint8_t EPD_ARABIC_BLOB[{len(blob)}] PROGMEM = {{",
    ]
    for i in range(0, len(blob), 24):
        chunk = blob[i : i + 24]
        lines.append("    " + ",".join(f"0x{b:02x}" for b in chunk) + ",")
    lines.append("};")
    lines.append("")
    for c, w, h, off, t in ui_entries:
        lines.append(f"static constexpr EpdBmp {c} = {{ {w}, {h}, {off} }}; // {t}")
    lines.append("")
    lines.append("static constexpr EpdBmp MED_DIGITS[10] = {")
    for d, w, h, off in num_digit_entries:
        lines.append(f"    {{ {w:2d}, {h:2d}, {off:6d} }}, // {d}")
    lines.append("};")
    lines.append("")
    lines.append("static constexpr EpdBmp SM_DIGITS[10] = {")
    for d, w, h, off in sm_digit_entries:
        lines.append(f"    {{ {w:2d}, {h:2d}, {off:6d} }}, // {d}")
    lines.append("};")
    lines.append("")
    lines.append("static constexpr SurahMeta SURAHS[114] = {")
    for num, ayahs, mk, w, h, off, ar in surah_entries:
        lines.append(
            f"    {{ {num:3d}, {ayahs:3d}, {'true ' if mk else 'false'}, {{ {w:3d}, {h:2d}, {off:6d} }} }}, // {ar}"
        )
    lines.append("};")
    lines.append("")

    OUT_HEADER.write_text("\n".join(lines), encoding="utf-8")
    print(f"Wrote {OUT_HEADER}")


if __name__ == "__main__":
    main()
