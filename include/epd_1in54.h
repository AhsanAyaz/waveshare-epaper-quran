#pragma once
#include <Arduino.h>
#include <SPI.h>
#include "arabic_epd_assets.h"

// Official Waveshare ESP32-S3-ePaper-1.54 SPI & Power Pins
static constexpr int PIN_EPD_PWR  = 6;  // ACTIVE LOW (0 = ON, 1 = OFF)
static constexpr int PIN_EPD_BUSY = 8;
static constexpr int PIN_EPD_RST  = 9;
static constexpr int PIN_EPD_DC   = 10;
static constexpr int PIN_EPD_CS   = 11;
static constexpr int PIN_EPD_SCK  = 12;
static constexpr int PIN_EPD_MOSI = 13;

static constexpr int EPD_W = 200;
static constexpr int EPD_H = 200;
static constexpr int EPD_BUF_SIZE = (EPD_W * EPD_H) / 8; // 5000 bytes

// Official Waveshare 1.54" V2 Full & Fast Partial Refresh LUTs
static const uint8_t WF_FULL_1IN54[159] = {
    0x80,0x48,0x40,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x40,0x48,0x80,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x80,0x48,0x40,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x40,0x48,0x80,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x0A,
    0x00,0x00,0x00,0x00,0x00,0x00,0x08,0x01,0x00,0x08,0x01,0x00,0x02,
    0x0A,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x22,0x22,0x22,0x22,0x22,0x22,0x00,
    0x00,0x00,0x22,0x17,0x41,0x00,0x32,0x20
};

static const uint8_t WF_PARTIAL_1IN54[159] = {
    0x00,0x40,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x80,0x80,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x40,0x40,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x00,0x80,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x0F,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x22,0x22,0x22,0x22,0x22,0x22,0x00,0x00,0x00,0x02,
    0x17,0x41,0xB0,0x32,0x28
};

class Epd1in54 {
public:
    uint8_t fb[EPD_BUF_SIZE];

    void begin() {
        pinMode(PIN_EPD_PWR, OUTPUT);
        digitalWrite(PIN_EPD_PWR, LOW); // Active-LOW: power ON e-paper rail
        delay(20);

        pinMode(PIN_EPD_CS, OUTPUT);
        pinMode(PIN_EPD_DC, OUTPUT);
        pinMode(PIN_EPD_RST, OUTPUT);
        pinMode(PIN_EPD_BUSY, INPUT);
        digitalWrite(PIN_EPD_CS, HIGH);
        digitalWrite(PIN_EPD_RST, HIGH);

        spi.begin(PIN_EPD_SCK, -1, PIN_EPD_MOSI, PIN_EPD_CS);
        clearWhite();
        partialCount = 0;
    }

    void wakeWithoutFlash() {
        digitalWrite(PIN_EPD_PWR, LOW);
        delay(20);
        initFull();
        sendCmd(0x24); sendBytes(fb, EPD_BUF_SIZE);
        sendCmd(0x26); sendBytes(fb, EPD_BUF_SIZE);
        initPartial();
        partialCount = 0;
    }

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

    // Minimal crisp 5x7 ASCII for tiny labels (WiFi / SD / Setup screen)
    void drawAscii(const char* s, int x, int y, int scale = 1, bool black = true);

    void flush(bool forceFull = false) {
        if (forceFull || partialCount >= 10) {
            initFull();
            displayBase();
            initPartial();
            partialCount = 0;
        } else {
            displayPart();
            partialCount++;
        }
    }

    void powerDownForOff() {
        // Put controller in deep sleep & cut EPD rail (image stays on paper forever!)
        sendCmd(0x10);
        sendData(0x01);
        delay(20);
        digitalWrite(PIN_EPD_PWR, HIGH);
    }

private:
    SPIClass spi{FSPI};
    int partialCount = 0;

    void waitBusy() {
        uint32_t t0 = millis();
        while (digitalRead(PIN_EPD_BUSY) == HIGH && (millis() - t0) < 4000) {
            vTaskDelay(pdMS_TO_TICKS(5));
        }
    }

    void hwReset() {
        digitalWrite(PIN_EPD_RST, HIGH); delay(30);
        digitalWrite(PIN_EPD_RST, LOW);  delay(15);
        digitalWrite(PIN_EPD_RST, HIGH); delay(30);
    }

    void sendCmd(uint8_t cmd) {
        spi.beginTransaction(SPISettings(10000000, MSBFIRST, SPI_MODE0));
        digitalWrite(PIN_EPD_DC, LOW);
        digitalWrite(PIN_EPD_CS, LOW);
        spi.transfer(cmd);
        digitalWrite(PIN_EPD_CS, HIGH);
        spi.endTransaction();
    }

    void sendData(uint8_t data) {
        spi.beginTransaction(SPISettings(10000000, MSBFIRST, SPI_MODE0));
        digitalWrite(PIN_EPD_DC, HIGH);
        digitalWrite(PIN_EPD_CS, LOW);
        spi.transfer(data);
        digitalWrite(PIN_EPD_CS, HIGH);
        spi.endTransaction();
    }

    void sendBytes(const uint8_t* data, size_t len) {
        spi.beginTransaction(SPISettings(10000000, MSBFIRST, SPI_MODE0));
        digitalWrite(PIN_EPD_DC, HIGH);
        digitalWrite(PIN_EPD_CS, LOW);
        spi.writeBytes(data, len);
        digitalWrite(PIN_EPD_CS, HIGH);
        spi.endTransaction();
    }

    void setWindow(uint16_t xs, uint16_t ys, uint16_t xe, uint16_t ye) {
        sendCmd(0x44);
        sendData((xs >> 3) & 0xFF);
        sendData((xe >> 3) & 0xFF);
        sendCmd(0x45);
        sendData(ys & 0xFF);
        sendData((ys >> 8) & 0xFF);
        sendData(ye & 0xFF);
        sendData((ye >> 8) & 0xFF);
    }

    void setCursor(uint16_t xs, uint16_t ys) {
        sendCmd(0x4E); sendData(xs & 0xFF);
        sendCmd(0x4F); sendData(ys & 0xFF); sendData((ys >> 8) & 0xFF);
    }

    void setLut(const uint8_t* lut) {
        sendCmd(0x32);
        sendBytes(lut, 153);
        waitBusy();
        sendCmd(0x3F); sendData(lut[153]);
        sendCmd(0x03); sendData(lut[154]);
        sendCmd(0x04); sendData(lut[155]); sendData(lut[156]); sendData(lut[157]);
        sendCmd(0x2C); sendData(lut[158]);
    }

    void initFull() {
        hwReset();
        waitBusy();
        sendCmd(0x12); // SWRESET
        waitBusy();

        sendCmd(0x01); sendData(0xC7); sendData(0x00); sendData(0x01);
        sendCmd(0x11); sendData(0x01);
        setWindow(0, EPD_W - 1, EPD_H - 1, 0);
        sendCmd(0x3C); sendData(0x01);
        sendCmd(0x18); sendData(0x80);
        sendCmd(0x22); sendData(0xB1);
        sendCmd(0x20);
        setCursor(0, EPD_H - 1);
        waitBusy();
        setLut(WF_FULL_1IN54);
    }

    void initPartial() {
        hwReset();
        waitBusy();
        setLut(WF_PARTIAL_1IN54);
        sendCmd(0x37);
        for (int i = 0; i < 10; i++) sendData(i == 5 ? 0x40 : 0x00);
        sendCmd(0x3C); sendData(0x80);
        sendCmd(0x22); sendData(0xC0);
        sendCmd(0x20);
        waitBusy();
    }

    void displayBase() {
        sendCmd(0x24); sendBytes(fb, EPD_BUF_SIZE);
        sendCmd(0x26); sendBytes(fb, EPD_BUF_SIZE);
        sendCmd(0x22); sendData(0xC7);
        sendCmd(0x20);
        waitBusy();
    }

    void displayPart() {
        sendCmd(0x24); sendBytes(fb, EPD_BUF_SIZE);
        sendCmd(0x22); sendData(0xCF);
        sendCmd(0x20);
        waitBusy();
    }
};
