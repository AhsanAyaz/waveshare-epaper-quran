#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "arabic_epd_assets.h"

static constexpr int EPD_W = 200;
static constexpr int EPD_H = 200;
static constexpr int EPD_BUF_SIZE = (EPD_W * EPD_H) / 8; // 5000 bytes

// Compact 5x7 ASCII font (chars 32..122) for WiFi/SD labels & Wi-Fi Setup Portal
static const uint8_t EPD_FONT5X7[][5] PROGMEM = {
    {0x00,0x00,0x00,0x00,0x00}, // ' '
    {0x00,0x00,0x5F,0x00,0x00}, // '!'
    {0x00,0x07,0x00,0x07,0x00}, // '"'
    {0x14,0x7F,0x14,0x7F,0x14}, // '#'
    {0x24,0x2A,0x7F,0x2A,0x12}, // '$'
    {0x23,0x13,0x08,0x64,0x62}, // '%'
    {0x36,0x49,0x55,0x22,0x50}, // '&'
    {0x00,0x05,0x03,0x00,0x00}, // '''
    {0x00,0x1C,0x22,0x41,0x00}, // '('
    {0x00,0x41,0x22,0x1C,0x00}, // ')'
    {0x14,0x08,0x3E,0x08,0x14}, // '*'
    {0x08,0x08,0x3E,0x08,0x08}, // '+'
    {0x00,0x50,0x30,0x00,0x00}, // ','
    {0x08,0x08,0x08,0x08,0x08}, // '-'
    {0x00,0x60,0x60,0x00,0x00}, // '.'
    {0x20,0x10,0x08,0x04,0x02}, // '/'
    {0x3E,0x51,0x49,0x45,0x3E}, // '0'
    {0x00,0x42,0x7F,0x40,0x00}, // '1'
    {0x42,0x61,0x51,0x49,0x46}, // '2'
    {0x21,0x41,0x45,0x4B,0x31}, // '3'
    {0x18,0x14,0x12,0x7F,0x10}, // '4'
    {0x27,0x45,0x45,0x45,0x39}, // '5'
    {0x3C,0x4A,0x49,0x49,0x30}, // '6'
    {0x01,0x71,0x09,0x05,0x03}, // '7'
    {0x36,0x49,0x49,0x49,0x36}, // '8'
    {0x06,0x49,0x49,0x29,0x1E}, // '9'
    {0x00,0x36,0x36,0x00,0x00}, // ':'
    {0x00,0x56,0x36,0x00,0x00}, // ';'
    {0x08,0x14,0x22,0x41,0x00}, // '<'
    {0x14,0x14,0x14,0x14,0x14}, // '='
    {0x00,0x41,0x22,0x14,0x08}, // '>'
    {0x02,0x01,0x51,0x09,0x06}, // '?'
    {0x32,0x49,0x79,0x41,0x3E}, // '@'
    {0x7E,0x11,0x11,0x11,0x7E}, // 'A'
    {0x7F,0x49,0x49,0x49,0x36}, // 'B'
    {0x3E,0x41,0x41,0x41,0x22}, // 'C'
    {0x7F,0x41,0x41,0x22,0x1C}, // 'D'
    {0x7F,0x49,0x49,0x49,0x41}, // 'E'
    {0x7F,0x09,0x09,0x09,0x01}, // 'F'
    {0x3E,0x41,0x49,0x49,0x7A}, // 'G'
    {0x7F,0x08,0x08,0x08,0x7F}, // 'H'
    {0x00,0x41,0x7F,0x41,0x00}, // 'I'
    {0x20,0x40,0x41,0x3F,0x01}, // 'J'
    {0x7F,0x08,0x14,0x22,0x41}, // 'K'
    {0x7F,0x40,0x40,0x40,0x40}, // 'L'
    {0x7F,0x02,0x0C,0x02,0x7F}, // 'M'
    {0x7F,0x04,0x08,0x10,0x7F}, // 'N'
    {0x3E,0x41,0x41,0x41,0x3E}, // 'O'
    {0x7F,0x09,0x09,0x09,0x06}, // 'P'
    {0x3E,0x41,0x51,0x21,0x5E}, // 'Q'
    {0x7F,0x09,0x19,0x29,0x46}, // 'R'
    {0x46,0x49,0x49,0x49,0x31}, // 'S'
    {0x01,0x01,0x7F,0x01,0x01}, // 'T'
    {0x3F,0x40,0x40,0x40,0x3F}, // 'U'
    {0x1F,0x20,0x40,0x20,0x1F}, // 'V'
    {0x3F,0x40,0x38,0x40,0x3F}, // 'W'
    {0x63,0x14,0x08,0x14,0x63}, // 'X'
    {0x07,0x08,0x70,0x08,0x07}, // 'Y'
    {0x61,0x51,0x49,0x45,0x43}, // 'Z'
    {0x00,0x7F,0x41,0x41,0x00}, // '['
    {0x02,0x04,0x08,0x10,0x20}, // '\'
    {0x00,0x41,0x41,0x7F,0x00}, // ']'
    {0x04,0x02,0x01,0x02,0x04}, // '^'
    {0x40,0x40,0x40,0x40,0x40}, // '_'
    {0x00,0x01,0x02,0x04,0x00}, // '`'
    {0x20,0x54,0x54,0x54,0x78}, // 'a'
    {0x7F,0x48,0x44,0x44,0x38}, // 'b'
    {0x38,0x44,0x44,0x44,0x20}, // 'c'
    {0x38,0x44,0x44,0x48,0x7F}, // 'd'
    {0x38,0x54,0x54,0x54,0x18}, // 'e'
    {0x08,0x7E,0x09,0x01,0x02}, // 'f'
    {0x0C,0x52,0x52,0x52,0x3E}, // 'g'
    {0x7F,0x08,0x04,0x04,0x78}, // 'h'
    {0x00,0x44,0x7D,0x40,0x00}, // 'i'
    {0x20,0x40,0x44,0x3D,0x00}, // 'j'
    {0x7F,0x10,0x28,0x44,0x00}, // 'k'
    {0x00,0x41,0x7F,0x40,0x00}, // 'l'
    {0x7C,0x04,0x18,0x04,0x78}, // 'm'
    {0x7C,0x08,0x04,0x04,0x78}, // 'n'
    {0x38,0x44,0x44,0x44,0x38}, // 'o'
    {0x7C,0x14,0x14,0x14,0x08}, // 'p'
    {0x08,0x14,0x14,0x18,0x7C}, // 'q'
    {0x7C,0x08,0x04,0x04,0x08}, // 'r'
    {0x48,0x54,0x54,0x54,0x20}, // 's'
    {0x04,0x3F,0x44,0x40,0x20}, // 't'
    {0x3C,0x40,0x40,0x20,0x7C}, // 'u'
    {0x1C,0x20,0x40,0x20,0x1C}, // 'v'
    {0x3C,0x40,0x30,0x40,0x3C}, // 'w'
    {0x44,0x28,0x10,0x28,0x44}, // 'x'
    {0x0C,0x50,0x50,0x50,0x3C}, // 'y'
    {0x44,0x64,0x54,0x4C,0x44}, // 'z'
};

class EpdCanvas {
public:
    uint8_t fb[EPD_BUF_SIZE];

    EpdCanvas() { clearWhite(); }

    void clearWhite() { memset(fb, 0xFF, EPD_BUF_SIZE); }

    inline void setPixel(int x, int y, bool black) {
        if (x < 0 || x >= EPD_W || y < 0 || y >= EPD_H) return;
        int idx = y * 25 + (x >> 3);
        uint8_t mask = 0x80 >> (x & 7);
        if (black) fb[idx] &= ~mask;
        else       fb[idx] |=  mask;
    }

    void fillRect(int x, int y, int w, int h, bool black) {
        for (int yy = y; yy < y + h; yy++) {
            for (int xx = x; xx < x + w; xx++) setPixel(xx, yy, black);
        }
    }

    void drawRect(int x, int y, int w, int h, bool black) {
        drawHLine(x, y, w, black);
        drawHLine(x, y + h - 1, w, black);
        drawVLine(x, y, h, black);
        drawVLine(x + w - 1, y, h, black);
    }

    // Crisp 1-bit rounded rectangle (2px chamfered corners, ideal for small 200x200 pills/tiles)
    void drawRoundRect(int x, int y, int w, int h, bool black = true) {
        if (w < 4 || h < 4) { drawRect(x, y, w, h, black); return; }
        drawHLine(x + 2, y, w - 4, black);
        drawHLine(x + 2, y + h - 1, w - 4, black);
        drawVLine(x, y + 2, h - 4, black);
        drawVLine(x + w - 1, y + 2, h - 4, black);
        setPixel(x + 1, y + 1, black);
        setPixel(x + w - 2, y + 1, black);
        setPixel(x + 1, y + h - 2, black);
        setPixel(x + w - 2, y + h - 2, black);
    }

    void fillRoundRect(int x, int y, int w, int h, bool black = true) {
        if (w < 4 || h < 4) { fillRect(x, y, w, h, black); return; }
        drawHLine(x + 2, y, w - 4, black);
        drawHLine(x + 1, y + 1, w - 2, black);
        fillRect(x, y + 2, w, h - 4, black);
        drawHLine(x + 1, y + h - 2, w - 2, black);
        drawHLine(x + 2, y + h - 1, w - 4, black);
    }

    void drawHLine(int x, int y, int w, bool black = true) {
        for (int i = 0; i < w; i++) setPixel(x + i, y, black);
    }

    void drawVLine(int x, int y, int h, bool black = true) {
        for (int i = 0; i < h; i++) setPixel(x, y + i, black);
    }

    void drawLine(int x0, int y0, int x1, int y1, bool black = true) {
        int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
        int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
        int err = dx + dy;
        for (;;) {
            setPixel(x0, y0, black);
            if (x0 == x1 && y0 == y1) break;
            int e2 = 2 * err;
            if (e2 >= dy) { err += dy; x0 += sx; }
            if (e2 <= dx) { err += dx; y0 += sy; }
        }
    }

    void drawCircle(int cx, int cy, int r, bool black = true) {
        int x = r, y = 0, err = 1 - r;
        while (x >= y) {
            setPixel(cx + x, cy + y, black); setPixel(cx + y, cy + x, black);
            setPixel(cx - y, cy + x, black); setPixel(cx - x, cy + y, black);
            setPixel(cx - x, cy - y, black); setPixel(cx - y, cy - x, black);
            setPixel(cx + y, cy - x, black); setPixel(cx + x, cy - y, black);
            y++;
            if (err < 0) err += 2 * y + 1;
            else { x--; err += 2 * (y - x + 1); }
        }
    }

    void fillCircle(int cx, int cy, int r, bool black = true) {
        for (int dy = -r; dy <= r; dy++) {
            int dx = (int)sqrtf((float)(r * r - dy * dy) + 0.5f);
            drawHLine(cx - dx, cy + dy, 2 * dx + 1, black);
        }
    }

    void drawOctagon(int cx, int cy, int r, bool black = true) {
        int k = (r * 44) / 100;
        int px[8] = { cx - k, cx + k, cx + r, cx + r, cx + k, cx - k, cx - r, cx - r };
        int py[8] = { cy - r, cy - r, cy - k, cy + k, cy + r, cy + r, cy + k, cy - k };
        for (int i = 0; i < 8; i++) {
            int j = (i + 1) & 7;
            drawLine(px[i], py[i], px[j], py[j], black);
        }
    }

    void drawPlayTriangle(int x, int y, int h, bool black = true) {
        int half = h / 2;
        for (int dy = -half; dy <= half; dy++) {
            int span = ((half - abs(dy)) * 12) / 10 + 1;
            drawHLine(x, y + dy, span, black);
        }
    }

    void drawBmp(const EpdBmp& bmp, int x, int y, bool invert = false) {
        const uint8_t* ptr = EPD_ARABIC_BLOB + bmp.offset;
        int rowBytes = (bmp.width + 7) / 8;
        for (int row = 0; row < bmp.height; row++) {
            for (int col = 0; col < bmp.width; col++) {
                uint8_t byteVal = pgm_read_byte(ptr + row * rowBytes + (col >> 3));
                bool ink = (byteVal & (0x80 >> (col & 7))) != 0;
                if (ink) setPixel(x + col, y + row, !invert);
            }
        }
    }

    void drawBmpCentered(const EpdBmp& bmp, int cx, int cy, bool invert = false) {
        drawBmp(bmp, cx - bmp.width / 2, cy - bmp.height / 2, invert);
    }

    int measureNumber(int num, const EpdBmp* digits, int gap = 3) {
        char buf[12];
        snprintf(buf, sizeof(buf), "%d", num);
        int total = 0;
        for (int i = 0; buf[i]; i++) {
            int d = buf[i] - '0';
            if (d < 0 || d > 9) continue;
            if (i > 0) total += gap;
            total += digits[d].width;
        }
        return total;
    }

    void drawNumber(int num, int x, int cy, const EpdBmp* digits, int gap = 3, bool invert = false) {
        char buf[12];
        snprintf(buf, sizeof(buf), "%d", num);
        int cx = x;
        for (int i = 0; buf[i]; i++) {
            int d = buf[i] - '0';
            if (d < 0 || d > 9) continue;
            drawBmp(digits[d], cx, cy - digits[d].height / 2, invert);
            cx += digits[d].width + gap;
        }
    }

    void drawAscii(const char* s, int x, int y, int scale = 1, bool black = true) {
        int cx = x;
        for (int i = 0; s[i]; i++) {
            char c = s[i];
            if (c < 32 || c > 122) c = ' ';
            const uint8_t* glyph = EPD_FONT5X7[c - 32];
            for (int col = 0; col < 5; col++) {
                uint8_t bits = pgm_read_byte(&glyph[col]);
                for (int row = 0; row < 7; row++) {
                    if (bits & (1 << row)) {
                        if (scale == 1) setPixel(cx + col, y + row, black);
                        else fillRect(cx + col * scale, y + row * scale, scale, scale, black);
                    }
                }
            }
            cx += 6 * scale;
        }
    }
};
