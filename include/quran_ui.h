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

struct QuranUiState {
    int currentSurah = 0;     // 0..113
    int playingSurah = -1;    // 0..113 or -1
    AudioState audioState = AUDIO_IDLE;
    bool sdReady = false;
    bool wifiConnected = false;
    int batteryPct = 100;     // 0..100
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

static inline void drawEqBars(EpdCanvas& canvas, int x, int cy) {
    static const int H[5] = { 5, 11, 7, 13, 6 };
    for (int i = 0; i < 5; i++) {
        canvas.fillRect(x + i * 4, cy - H[i] / 2, 3, H[i], true);
    }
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

static inline void drawSurahCard(EpdCanvas& canvas, const QuranUiState& ui) {
    int idx = ui.currentSurah;
    if (idx < 0) idx = 0;
    if (idx > 113) idx = 113;
    const SurahMeta& s = SURAHS[idx];
    AudioState st = ui.audioState;
    int playIdx = ui.playingSurah;

    canvas.clearWhite();
    drawMushafFrame(canvas);

    // Top bar inside corners: Makki/Madani left | WiFi/SD + Battery right
    const EpdBmp& revBmp = s.isMeccan ? LBL_MAKKI : LBL_MADANI;
    canvas.drawBmp(revBmp, 22, 22 - revBmp.height / 2);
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

    // Huge Crisp Arabic Surah Name (no "Surah" prefix, cy=92)
    canvas.drawBmpCentered(s.nameBmp, 100, 92);

    // Centered Ayah count right below name (cy=135) with flanking rules
    const EpdBmp& unit = (s.ayahs <= 10) ? LBL_AYAT_PLUR : LBL_AYAT_SING;
    int ayW = canvas.measureNumber(s.ayahs, SM_DIGITS, 2);
    int gap = 5;
    int totW = ayW + gap + unit.width;
    int ax = 100 - totW / 2;
    canvas.drawNumber(s.ayahs, ax, 135, SM_DIGITS, 2);
    canvas.drawBmp(unit, ax + ayW + gap, 135 - unit.height / 2);
    int leftRuleW = ax - 32;
    if (leftRuleW > 4) {
        canvas.drawHLine(24, 135, leftRuleW, true);
        canvas.drawHLine(ax + totW + 8, 135, leftRuleW, true);
    }

    // Big Circular Play / Pause Icon Button (cy=169, r=18) - pure icons, no text!
    const int cx = 100, cy = 169, r = 18;
    if (st == AUDIO_PLAYING && playIdx == idx) {
        // Solid black circle + crisp white Pause bars + flanking equalizer waves
        canvas.fillCircle(cx, cy, r, true);
        canvas.fillRect(cx - 5, cy - 6, 4, 13, false);
        canvas.fillRect(cx + 2, cy - 6, 4, 13, false);
        drawEqBars(canvas, 46, cy);
        drawEqBars(canvas, 136, cy);
    } else if (st == AUDIO_PAUSED && playIdx == idx) {
        // Double concentric ring + Play triangle (indicates paused mid-Surah)
        canvas.drawCircle(cx, cy, r, true);
        canvas.drawCircle(cx, cy, r - 1, true);
        canvas.drawCircle(cx, cy, r - 4, true);
        canvas.drawPlayTriangle(cx - 4, cy, 12, true);
    } else if (st == AUDIO_CONNECTING && playIdx == idx) {
        // Outlined circle + 3 loading dots
        canvas.drawCircle(cx, cy, r, true);
        canvas.drawCircle(cx, cy, r - 1, true);
        canvas.fillCircle(cx - 7, cy, 2, true);
        canvas.fillCircle(cx,     cy, 2, true);
        canvas.fillCircle(cx + 7, cy, 2, true);
    } else if (st == AUDIO_ERROR) {
        // Outlined circle + bold X
        canvas.drawCircle(cx, cy, r, true);
        canvas.drawCircle(cx, cy, r - 1, true);
        for (int o = -1; o <= 1; o++) {
            canvas.drawLine(cx - 6 + o, cy - 6, cx + 6 + o, cy + 6, true);
            canvas.drawLine(cx + 6 + o, cy - 6, cx - 6 + o, cy + 6, true);
        }
    } else {
        // Idle: clean thick outlined circle + big Play triangle
        canvas.drawCircle(cx, cy, r, true);
        canvas.drawCircle(cx, cy, r - 1, true);
        canvas.drawPlayTriangle(cx - 4, cy, 14, true);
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
