#pragma once
#include "epd_canvas.h"

// Shared UI enums & state used by BOTH ESP32 firmware and the local PC simulator
enum AudioState {
    AUDIO_IDLE = 0,
    AUDIO_CONNECTING = 1,
    AUDIO_PLAYING = 2,
    AUDIO_PAUSED = 3,
    AUDIO_ERROR = 4
};

// Bottom icon strip on main Surah Card: [<] [>] (Play) [#] [Vol]
enum UiFocus {
    FOCUS_PREV = 0,
    FOCUS_NEXT = 1,
    FOCUS_PLAY = 2,
    FOCUS_JUMP = 3,
    FOCUS_VOL  = 4,
    FOCUS_COUNT = 5
};

enum UiMode {
    UI_CARD = 0,
    UI_JUMP_GRID = 1
};

static constexpr int VOLUME_LEVELS = 4; // 0=Soft, 1=Medium, 2=Loud, 3=Max
static constexpr float VOLUME_GAINS[VOLUME_LEVELS] = { 0.35f, 0.58f, 0.80f, 1.00f };
static constexpr int JUMP_TILE_COUNT = 13; // 12 decade tiles (0..11) + Back (12)

struct QuranUiState {
    int currentSurah = 0;         // 0..113
    int playingSurah = -1;        // 0..113 or -1
    AudioState audioState = AUDIO_IDLE;
    bool sdReady = false;
    bool wifiConnected = false;
    int batteryPct = 100;         // 0..100
    UiMode uiMode = UI_CARD;      // Main card or Decade Jump Grid
    UiFocus focus = FOCUS_PLAY;   // Focused action icon on card
    int jumpCursor = 0;           // 0..11 = decades, 12 = Back
    int volumeLevel = 2;          // 0..3 (default Loud)
};

namespace QuranUI {

static inline void drawCornerOrnament(EpdCanvas& canvas, int x, int y, int dx, int dy) {
    canvas.drawLine(x, y, x + dx * 8, y, true);
    canvas.drawLine(x, y, x, y + dy * 8, true);
    int x0 = (x + dx * 2 < x + dx * 4) ? (x + dx * 2) : (x + dx * 4);
    int y0 = (y + dy * 2 < y + dy * 4) ? (y + dy * 2) : (y + dy * 4);
    canvas.fillRect(x0, y0, 3, 3, true);
}

static inline void drawMushafFrame(EpdCanvas& canvas) {
    // Double outer border (2px outer + 1px inner)
    canvas.drawRect(3, 3, 194, 194, true);
    canvas.drawRect(4, 4, 192, 192, true);
    canvas.drawRect(7, 7, 186, 186, true);
    // Geometric Islamic corner motifs
    drawCornerOrnament(canvas, 10, 10,  1,  1);
    drawCornerOrnament(canvas, 189, 10, -1,  1);
    drawCornerOrnament(canvas, 10, 189,  1, -1);
    drawCornerOrnament(canvas, 189, 189, -1, -1);
}

static inline void drawBatteryIcon(EpdCanvas& canvas, int x, int y, int pct) {
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    canvas.drawRect(x, y, 22, 11, true);
    canvas.fillRect(x + 22, y + 3, 2, 5, true);
    int w = (pct * 18 + 50) / 100;
    if (w < 1 && pct > 0) w = 1;
    if (w > 18) w = 18;
    if (w > 0) canvas.fillRect(x + 2, y + 2, w, 7, true);
}

static inline void drawWifiIcon(EpdCanvas& canvas, int cx, int cy) {
    // Crisp 1-bit Wi-Fi dot + 2 upper signal arcs
    canvas.fillRect(cx - 1, cy + 3, 3, 3, true);
    for (int dx = -4; dx <= 4; dx++) {
        int dy = (dx * dx) / 7;
        canvas.setPixel(cx + dx, cy - 1 + dy, true);
    }
    for (int dx = -7; dx <= 7; dx++) {
        int dy = (dx * dx) / 12;
        canvas.setPixel(cx + dx, cy - 4 + dy, true);
    }
}

static inline void drawMiniEqBars(EpdCanvas& canvas, int x, int cy) {
    static const int H[4] = { 4, 9, 6, 10 };
    for (int i = 0; i < 4; i++) {
        canvas.fillRect(x + i * 3, cy - H[i] / 2, 2, H[i], true);
    }
}

static inline void drawChevronLeft(EpdCanvas& canvas, int cx, int cy, int halfH, bool black) {
    // Crisp 3px-thick '<' chevron (distinct from the solid Play triangle!)
    int tipX = cx - 3;
    for (int dy = -halfH; dy <= halfH; dy++) {
        int x = tipX + abs(dy);
        canvas.drawHLine(x, cy + dy, 3, black);
    }
}

static inline void drawChevronRight(EpdCanvas& canvas, int cx, int cy, int halfH, bool black) {
    // Crisp 3px-thick '>' chevron (distinct from the solid Play triangle!)
    int tipX = cx + 3;
    for (int dy = -halfH; dy <= halfH; dy++) {
        int x = tipX - abs(dy) - 2;
        canvas.drawHLine(x, cy + dy, 3, black);
    }
}

static inline void drawGridIcon(EpdCanvas& canvas, int cx, int cy, bool black) {
    // Crisp 3x3 grid icon (13x13px) for Jump to Surah
    int x0 = cx - 6;
    int y0 = cy - 6;
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) {
            canvas.fillRect(x0 + c * 5, y0 + r * 5, 3, 3, black);
        }
    }
}

static inline void drawVolumeIcon(EpdCanvas& canvas, int cx, int cy, int level, bool black) {
    if (level < 0) level = 0;
    if (level >= VOLUME_LEVELS) level = VOLUME_LEVELS - 1;

    // Mini speaker cone on the left side (x: cx-10 .. cx-5)
    canvas.fillRect(cx - 10, cy - 2, 2, 5, black);
    canvas.drawVLine(cx - 8, cy - 3, 7, black);
    canvas.drawVLine(cx - 7, cy - 4, 9, black);
    canvas.drawVLine(cx - 6, cy - 5, 11, black);

    // 4 vertical level bars (1..4 active; inactive shown as tiny bottom dots)
    static const int BAR_H[4] = { 4, 7, 10, 13 };
    int baseY = cy + 6;
    for (int i = 0; i < VOLUME_LEVELS; i++) {
        int bx = cx - 3 + i * 3;
        if (i <= level) {
            int h = BAR_H[i];
            canvas.fillRect(bx, baseY - h, 2, h, black);
        } else {
            canvas.fillRect(bx, baseY - 2, 2, 2, black);
        }
    }
}

static inline void drawFocusPointer(EpdCanvas& canvas, int cx, int tipY) {
    // Tiny upward triangle pointer right beneath the focused button
    canvas.setPixel(cx, tipY, true);
    canvas.drawHLine(cx - 1, tipY + 1, 3, true);
    canvas.drawHLine(cx - 2, tipY + 2, 5, true);
}

static inline void drawPillButton(EpdCanvas& canvas, int cx, int cy, int w, int h, bool focused) {
    int x = cx - w / 2;
    int y = cy - h / 2;
    if (focused) {
        canvas.fillRoundRect(x, y, w, h, true);
        drawFocusPointer(canvas, cx, y + h + 2);
    } else {
        canvas.drawRoundRect(x, y, w, h, true);
    }
}

static inline void drawAsciiBoldCentered(EpdCanvas& canvas, const char* s, int cx, int cy, bool black) {
    int len = (int)strlen(s);
    int w = len * 6 - 1;
    int x = cx - w / 2;
    int y = cy - 3;
    canvas.drawAscii(s, x, y, 1, black);
    canvas.drawAscii(s, x + 1, y, 1, black);
}

static inline void drawPowerOffCover(EpdCanvas& canvas) {
    canvas.clearWhite();
    drawMushafFrame(canvas);

    // Top ornamental octagon with small diamond center
    canvas.drawOctagon(100, 44, 15, true);
    canvas.drawOctagon(100, 44, 11, true);
    canvas.drawLine(97, 44, 100, 41, true);
    canvas.drawLine(100, 41, 103, 44, true);
    canvas.drawLine(103, 44, 100, 47, true);
    canvas.drawLine(100, 47, 97, 44, true);
    canvas.fillRect(99, 43, 3, 3, true);
    canvas.drawHLine(24, 44, 54, true);
    canvas.drawHLine(122, 44, 54, true);

    // Center calligraphy: القُرْآنُ الكَرِيم
    canvas.drawBmpCentered(LBL_QURAN_COVER, 100, 104);

    // Subtle lower rule + reciter name
    canvas.drawHLine(36, 148, 128, true);
    canvas.drawBmpCentered(LBL_RECITER_COVER, 100, 168);
}

static inline void drawJumpGrid(EpdCanvas& canvas, const QuranUiState& ui) {
    static const char* LABELS[12] = {
        "1-10", "11-20", "21-30",
        "31-40", "41-50", "51-60",
        "61-70", "71-80", "81-90",
        "91-100", "101-110", "111-114"
    };

    int curDecade = ui.currentSurah / 10;
    if (curDecade < 0) curDecade = 0;
    if (curDecade > 11) curDecade = 11;

    int cur = ui.jumpCursor;
    if (cur < 0) cur = 0;
    if (cur >= JUMP_TILE_COUNT) cur = JUMP_TILE_COUNT - 1;

    canvas.clearWhite();
    drawMushafFrame(canvas);

    // Header: "1 - 114" with flanking rules
    canvas.drawHLine(22, 22, 42, true);
    canvas.drawHLine(136, 22, 42, true);
    drawAsciiBoldCentered(canvas, "1 - 114", 100, 22, true);

    // 3x4 Decade Grid (tiles 54x25, 5px horizontal gap, 4px vertical gap)
    const int startX = 14;
    const int startY = 34;
    const int tileW  = 54;
    const int tileH  = 25;
    const int gapX   = 5;
    const int gapY   = 4;

    for (int i = 0; i < 12; i++) {
        int row = i / 3;
        int col = i % 3;
        int tx = startX + col * (tileW + gapX);
        int ty = startY + row * (tileH + gapY);
        bool selected = (cur == i);
        bool isCurrent = (curDecade == i);

        if (selected) {
            canvas.fillRoundRect(tx, ty, tileW, tileH, true);
            drawAsciiBoldCentered(canvas, LABELS[i], tx + tileW / 2, ty + tileH / 2, false);
        } else {
            canvas.drawRoundRect(tx, ty, tileW, tileH, true);
            drawAsciiBoldCentered(canvas, LABELS[i], tx + tileW / 2, ty + tileH / 2, true);
        }

        // Small corner pip indicates the decade of the currently active Surah
        if (isCurrent) {
            canvas.fillRect(tx + tileW - 6, ty + 3, 3, 3, !selected);
        }
    }

    // Bottom Back button (index 12)
    char backLbl[20];
    snprintf(backLbl, sizeof(backLbl), "< BACK (%d)", ui.currentSurah + 1);
    const int bx = 42, by = 156, bw = 116, bh = 23;
    bool backSel = (cur == 12);
    if (backSel) {
        canvas.fillRoundRect(bx, by, bw, bh, true);
        drawAsciiBoldCentered(canvas, backLbl, bx + bw / 2, by + bh / 2, false);
    } else {
        canvas.drawRoundRect(bx, by, bw, bh, true);
        drawAsciiBoldCentered(canvas, backLbl, bx + bw / 2, by + bh / 2, true);
    }
}

static inline void drawSurahCard(EpdCanvas& canvas, const QuranUiState& ui) {
    if (ui.uiMode == UI_JUMP_GRID) {
        drawJumpGrid(canvas, ui);
        return;
    }

    int idx = ui.currentSurah;
    if (idx < 0) idx = 0;
    if (idx > 113) idx = 113;
    const SurahMeta& s = SURAHS[idx];
    AudioState st = ui.audioState;
    int playIdx = ui.playingSurah;

    canvas.clearWhite();
    drawMushafFrame(canvas);

    // Top bar inside corners: Makki/Madani left | Playing EQ + WiFi/SD + Battery right
    const EpdBmp& revBmp = s.isMeccan ? LBL_MAKKI : LBL_MADANI;
    canvas.drawBmp(revBmp, 22, 22 - revBmp.height / 2);
    if (st == AUDIO_PLAYING)   drawMiniEqBars(canvas, 114, 22);
    if (ui.sdReady)            canvas.drawAscii("SD", 132, 19, 1, true);
    else if (ui.wifiConnected) drawWifiIcon(canvas, 139, 23);
    drawBatteryIcon(canvas, 154, 17, ui.batteryPct);

    // Octagonal Surah Number Medallion (cy=43, r=19/15) + flanking rules
    canvas.drawOctagon(100, 43, 19, true);
    canvas.drawOctagon(100, 43, 15, true);
    canvas.drawHLine(22, 43, 53, true);
    canvas.drawHLine(125, 43, 53, true);
    const EpdBmp* numDigs = (s.number >= 100) ? SM_DIGITS : MED_DIGITS;
    int numW = canvas.measureNumber(s.number, numDigs, 2);
    canvas.drawNumber(s.number, 100 - numW / 2, 43, numDigs, 2);

    // Huge Crisp Arabic Surah Name (no "Surah" prefix, cy=91)
    canvas.drawBmpCentered(s.nameBmp, 100, 91);

    // Centered Ayah count right below name (cy=131) with flanking rules
    const EpdBmp& unit = (s.ayahs <= 10) ? LBL_AYAT_PLUR : LBL_AYAT_SING;
    int ayW = canvas.measureNumber(s.ayahs, SM_DIGITS, 2);
    int gap = 5;
    int totW = ayW + gap + unit.width;
    int ax = 100 - totW / 2;
    canvas.drawNumber(s.ayahs, ax, 131, SM_DIGITS, 2);
    canvas.drawBmp(unit, ax + ayW + gap, 131 - unit.height / 2);
    int leftRuleW = ax - 32;
    if (leftRuleW > 4) {
        canvas.drawHLine(24, 131, leftRuleW, true);
        canvas.drawHLine(ax + totW + 8, 131, leftRuleW, true);
    }

    // Bottom Tap-Only 5-Icon Action Bar (cy=165): [<] [>] (Play) [#] [Vol]
    const int barY = 165;

    // 1. Previous Surah (<)
    {
        bool foc = (ui.focus == FOCUS_PREV);
        drawPillButton(canvas, 31, barY, 24, 24, foc);
        drawChevronLeft(canvas, 30, barY, 5, !foc);
    }

    // 2. Next Surah (>)
    {
        bool foc = (ui.focus == FOCUS_NEXT);
        drawPillButton(canvas, 61, barY, 24, 24, foc);
        drawChevronRight(canvas, 62, barY, 5, !foc);
    }

    // 3. Center Hero Play / Pause Circle (cx=100, cy=165, r=16)
    {
        const int cx = 100, cy = barY, r = 16;
        bool foc = (ui.focus == FOCUS_PLAY);
        bool iconBlack = !foc;

        if (foc) {
            canvas.fillCircle(cx, cy, r, true);
            drawFocusPointer(canvas, cx, cy + r + 2);
        } else {
            canvas.drawCircle(cx, cy, r, true);
            canvas.drawCircle(cx, cy, r - 1, true);
            if (st == AUDIO_PAUSED && playIdx == idx) {
                canvas.drawCircle(cx, cy, r - 4, true);
            }
        }

        if (st == AUDIO_PLAYING && playIdx == idx) {
            canvas.fillRect(cx - 5, cy - 6, 4, 13, iconBlack);
            canvas.fillRect(cx + 2, cy - 6, 4, 13, iconBlack);
        } else if (st == AUDIO_PAUSED && playIdx == idx) {
            if (foc) canvas.drawCircle(cx, cy, r - 3, false);
            canvas.drawPlayTriangle(cx - 3, cy, 10, iconBlack);
        } else if (st == AUDIO_CONNECTING && playIdx == idx) {
            canvas.fillCircle(cx - 6, cy, 2, iconBlack);
            canvas.fillCircle(cx,     cy, 2, iconBlack);
            canvas.fillCircle(cx + 6, cy, 2, iconBlack);
        } else if (st == AUDIO_ERROR) {
            for (int o = -1; o <= 1; o++) {
                canvas.drawLine(cx - 5 + o, cy - 5, cx + 5 + o, cy + 5, iconBlack);
                canvas.drawLine(cx + 5 + o, cy - 5, cx - 5 + o, cy + 5, iconBlack);
            }
        } else {
            canvas.drawPlayTriangle(cx - 4, cy, 12, iconBlack);
        }
    }

    // 4. Jump Grid (#)
    {
        bool foc = (ui.focus == FOCUS_JUMP);
        drawPillButton(canvas, 139, barY, 24, 24, foc);
        drawGridIcon(canvas, 139, barY, !foc);
    }

    // 5. Volume (Speaker + 4 level bars)
    {
        bool foc = (ui.focus == FOCUS_VOL);
        drawPillButton(canvas, 169, barY, 26, 24, foc);
        drawVolumeIcon(canvas, 169, barY, ui.volumeLevel, !foc);
    }
}

static inline void drawPortalCard(EpdCanvas& canvas, const char* line) {
    canvas.clearWhite();
    canvas.fillRect(0, 0, 200, 28, true);
    canvas.drawAscii("WI-FI SETUP", 34, 8, 2, false);
    canvas.drawAscii("1. Join Wi-Fi:", 14, 46, 1, true);
    canvas.drawAscii("Quran-Paper-Setup", 14, 62, 1, true);
    canvas.drawAscii("2. Open browser:", 14, 92, 1, true);
    canvas.drawAscii("192.168.4.1", 14, 108, 2, true);
    canvas.drawHLine(12, 144, 176, true);
    canvas.drawAscii(line, 14, 156, 1, true);
    canvas.drawAscii("BOOT: Cancel", 14, 178, 1, true);
}

} // namespace QuranUI
