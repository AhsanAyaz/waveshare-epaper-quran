#include <Arduino.h>
#include <Wire.h>
#include <SD_MMC.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <driver/rtc_io.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>

#include <AudioFileSourceBuffer.h>
#include <AudioGeneratorMP3.h>

#include "arabic_epd_assets.h"
#include "epd_1in54.h"
#include "es8311_audio.h"
#include "wifi_config.h"

// Official Waveshare ESP32-S3-ePaper-1.54 Board Pins
static constexpr int PIN_VBAT_HOLD = 17; // ACTIVE HIGH: must stay HIGH on battery
static constexpr int PIN_BTN_BOOT  = 0;  // ACTIVE LOW
static constexpr int PIN_BTN_PWR   = 18; // ACTIVE LOW
static constexpr int PIN_BAT_ADC   = 4;  // 1:1 battery divider (Vbat = 2 * Vadc)
static constexpr int PIN_LED       = 3;  // Keep OFF
static constexpr int PIN_SD_CLK    = 39;
static constexpr int PIN_SD_CMD    = 41;
static constexpr int PIN_SD_D0     = 40;

// Compact 5x7 ASCII font (chars 32..122) for WiFi/SD labels & Wi-Fi Setup Portal
static const uint8_t FONT5X7[][5] PROGMEM = {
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

void Epd1in54::drawAscii(const char* s, int x, int y, int scale, bool black) {
    int cx = x;
    for (int i = 0; s[i]; i++) {
        char c = s[i];
        if (c < 32 || c > 122) c = ' ';
        const uint8_t* glyph = FONT5X7[c - 32];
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

Epd1in54 epd;
Preferences prefs;

// Shared state between Core 1 (UI / Buttons) and Core 0 (Audio / Wi-Fi)
enum AudioState { AUDIO_IDLE = 0, AUDIO_CONNECTING = 1, AUDIO_PLAYING = 2, AUDIO_PAUSED = 3, AUDIO_ERROR = 4 };
static volatile AudioState audioState = AUDIO_IDLE;
volatile bool audioPaused = false;
volatile bool abortAudioFlag = false;
static volatile int playingSurah = -1;
static volatile bool uiDirty = false;
static volatile bool sdReady = false;
static volatile bool wifiConnected = false;
static volatile bool audioTaskIdle = true;

enum AudioCmd { CMD_NONE = 0, CMD_PLAY = 1, CMD_STOP = 2, CMD_WIFI_RECONNECT = 3, CMD_PAUSE_TASK = 4 };
static volatile AudioCmd pendingCmd = CMD_NONE;
static volatile int pendingSurahIdx = 0;

// UI state (Core 1)
static int currentSurah = 0; // 0..113 (persisted in NVS)
static int batteryPct = 100;
static uint32_t lastBatteryPoll = 0;
static uint32_t lastActivityMs = 0;
static bool idleOffChecked = false;
static uint32_t errorClearAt = 0;
static constexpr uint32_t IDLE_AUTO_OFF_MS = 15UL * 60UL * 1000UL; // 15 min idle -> battery off (stays awake on USB)

// Wi-Fi config & On-Device Setup Portal
static String wifiSsid = DEFAULT_WIFI_SSID;
static String wifiPass = DEFAULT_WIFI_PASS;
static bool wifiPortalActive = false;
static WebServer* portalServer = nullptr;
static DNSServer* portalDns = nullptr;
static String portalSavedSsid = "";
static String portalSavedPass = "";
static bool portalGotCreds = false;

// ------------------------------------------------------------
// Fast HTTP Stream Source with Instant ID3v2 Skip (Core 0)
// ------------------------------------------------------------
class AudioFileSourceFastHTTP : public AudioFileSource {
public:
    AudioFileSourceFastHTTP() = default;
    ~AudioFileSourceFastHTTP() override { close(); }

    bool open(const char* url) override {
        close();
        if (abortAudioFlag) return false;
        savedUrl = url;

        uint32_t startOffset = 0;
        {
            WiFiClient probeClient;
            HTTPClient probeHttp;
            probeHttp.setConnectTimeout(4000);
            probeHttp.setTimeout(4000);
            if (probeHttp.begin(probeClient, savedUrl)) {
                probeHttp.addHeader("Range", "bytes=0-9");
                int code = probeHttp.GET();
                if (code == HTTP_CODE_PARTIAL_CONTENT || code == HTTP_CODE_OK) {
                    WiFiClient* st = probeHttp.getStreamPtr();
                    uint8_t hdr[10] = {};
                    int got = 0;
                    uint32_t t0 = millis();
                    while (got < 10 && !abortAudioFlag && (millis() - t0) < 2500) {
                        int av = st->available();
                        if (av > 0) {
                            int n = st->read(hdr + got, min(av, 10 - got));
                            if (n > 0) got += n;
                        } else {
                            vTaskDelay(pdMS_TO_TICKS(5));
                        }
                    }
                    if (got == 10 && hdr[0] == 'I' && hdr[1] == 'D' && hdr[2] == '3') {
                        uint32_t id3Len = ((uint32_t)(hdr[6] & 0x7F) << 21) |
                                          ((uint32_t)(hdr[7] & 0x7F) << 14) |
                                          ((uint32_t)(hdr[8] & 0x7F) << 7)  |
                                           (uint32_t)(hdr[9] & 0x7F);
                        startOffset = 10 + id3Len;
                    }
                }
                probeHttp.end();
            }
        }
        if (abortAudioFlag) return false;
        return openFromOffset(startOffset);
    }

    uint32_t read(void* data, uint32_t len) override { return readImpl(data, len, false); }
    uint32_t readNonBlock(void* data, uint32_t len) override { return readImpl(data, len, true); }
    bool seek(int32_t, int) override { return false; }
    bool close() override { http.end(); opened = false; return true; }
    bool isOpen() override { return opened && http.connected(); }
    uint32_t getSize() override { return totalLen; }
    uint32_t getPos() override { return pos; }

private:
    WiFiClient client;
    HTTPClient http;
    String savedUrl;
    bool opened = false;
    uint32_t baseOffset = 0, totalLen = 0, pos = 0;

    bool openFromOffset(uint32_t offset) {
        http.end();
        http.setConnectTimeout(5000);
        http.setTimeout(5000);
        if (!http.begin(client, savedUrl)) return false;
        if (offset > 0) {
            char rng[40];
            snprintf(rng, sizeof(rng), "bytes=%u-", offset);
            http.addHeader("Range", rng);
        }
        int code = http.GET();
        if (code != HTTP_CODE_OK && code != HTTP_CODE_PARTIAL_CONTENT) {
            http.end();
            return false;
        }
        baseOffset = offset;
        pos = 0;
        int sz = http.getSize();
        totalLen = (sz > 0) ? (uint32_t)sz : 0;
        opened = true;
        return true;
    }

    uint32_t readImpl(void* data, uint32_t len, bool nonBlock) {
        if (!opened || abortAudioFlag) return 0;
        if (totalLen > 0 && pos >= totalLen) return 0;
        if (totalLen > 0 && len > (totalLen - pos)) len = totalLen - pos;

        WiFiClient* st = http.getStreamPtr();
        if (!st) return 0;
        if (!nonBlock) {
            uint32_t t0 = millis();
            while (st->available() == 0 && !abortAudioFlag) {
                if (!http.connected() || (millis() - t0) > 4000) {
                    if (!abortAudioFlag && openFromOffset(baseOffset + pos)) {
                        st = http.getStreamPtr();
                        t0 = millis();
                        continue;
                    }
                    return 0;
                }
                vTaskDelay(pdMS_TO_TICKS(5));
            }
        }
        if (abortAudioFlag) return 0;
        int av = st->available();
        if (av <= 0) return 0;
        int toRead = (av < (int)len) ? av : (int)len;
        int got = st->read(reinterpret_cast<uint8_t*>(data), toRead);
        if (got > 0) { pos += got; return (uint32_t)got; }
        return 0;
    }
};

// Simple SD_MMC file source for 1-bit microSD playback (/surahs/001.mp3 .. 114.mp3)
class AudioFileSourceSDMMC : public AudioFileSource {
public:
    explicit AudioFileSourceSDMMC(const char* path) { open(path); }
    ~AudioFileSourceSDMMC() override { close(); }
    bool open(const char* path) override { close(); f = SD_MMC.open(path, FILE_READ); return (bool)f; }
    uint32_t read(void* data, uint32_t len) override {
        if (!f || abortAudioFlag) return 0;
        return f.read(reinterpret_cast<uint8_t*>(data), len);
    }
    bool seek(int32_t pos, int dir) override {
        if (!f) return false;
        if (dir == SEEK_SET) return f.seek(pos);
        if (dir == SEEK_CUR) return f.seek(f.position() + pos);
        if (dir == SEEK_END) return f.seek(f.size() + pos);
        return false;
    }
    bool close() override { if (f) f.close(); return true; }
    bool isOpen() override { return (bool)f; }
    uint32_t getSize() override { return f ? f.size() : 0; }
    uint32_t getPos() override { return f ? f.position() : 0; }
private:
    File f;
};

// ------------------------------------------------------------
// Helpers: Battery, NVS, Wi-Fi
// ------------------------------------------------------------
static int readBatteryPercent() {
    uint32_t sumMv = 0;
    for (int i = 0; i < 8; i++) sumMv += analogReadMilliVolts(PIN_BAT_ADC);
    int vbatMv = (int)((sumMv / 8) * 2); // 1:1 voltage divider on GPIO 4
    int pct = (vbatMv - 3300) * 100 / (4120 - 3300);
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    return pct;
}

static void saveStateToNvs() {
    prefs.begin("qpaper", false);
    prefs.putInt("surah", currentSurah);
    prefs.end();
}

static void loadStateAndWifi() {
    prefs.begin("qpaper", true);
    int savedSurah = prefs.getInt("surah", 0);
    if (savedSurah >= 0 && savedSurah < 114) currentSurah = savedSurah;
    String s = prefs.getString("ssid", "");
    String p = prefs.getString("pass", "");
    prefs.end();
    if (s.length() > 0) { wifiSsid = s; wifiPass = p; }

    if (sdReady && SD_MMC.exists("/wifi.txt")) {
        File f = SD_MMC.open("/wifi.txt", FILE_READ);
        if (f) {
            String s1 = f.readStringUntil('\n');
            String s2 = f.readStringUntil('\n');
            f.close();
            s1.trim(); s2.trim();
            if (s1.length() > 0) { wifiSsid = s1; wifiPass = s2; }
        }
    }
}

static void saveWifiToNvs(const String& ssid, const String& pass) {
    wifiSsid = ssid;
    wifiPass = pass;
    prefs.begin("qpaper", false);
    prefs.putString("ssid", ssid);
    prefs.putString("pass", pass);
    prefs.end();
}

static String htmlEscape(const String& in) {
    String out;
    for (size_t i = 0; i < in.length(); i++) {
        char c = in[i];
        if (c == '&') out += "&amp;";
        else if (c == '<') out += "&lt;";
        else if (c == '>') out += "&gt;";
        else if (c == '"') out += "&quot;";
        else out += c;
    }
    return out;
}

static void configureWifiCountrySE() {
    wifi_country_t se = {};
    memcpy(se.cc, "SE", 2);
    se.schan = 1;
    se.nchan = 13;
    se.policy = WIFI_COUNTRY_POLICY_MANUAL;
    esp_wifi_set_country(&se);
}

static String resolveTargetSsid() {
    auto norm = [](String s) {
        s.replace("\xE2\x80\x99", "");
        s.replace("\xE2\x80\x98", "");
        s.replace("'", "");
        s.replace(" ", "");
        s.toLowerCase();
        return s;
    };
    String want = norm(wifiSsid);
    configureWifiCountrySE();
    int n = WiFi.scanNetworks();
    String matched = wifiSsid;
    for (int i = 0; i < n; i++) {
        String ssid = WiFi.SSID(i);
        if (norm(ssid) == want) { matched = ssid; break; }
    }
    WiFi.scanDelete();
    return matched;
}

static bool ensureWifiConnected() {
    if (WiFi.status() == WL_CONNECTED) { wifiConnected = true; return true; }
    if (wifiSsid.length() == 0) return false;
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
    String target = resolveTargetSsid();
    if (abortAudioFlag) return false;
    WiFi.begin(target.c_str(), wifiPass.c_str());
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && (millis() - t0) < 10000 && !abortAudioFlag) {
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    bool ok = (WiFi.status() == WL_CONNECTED);
    wifiConnected = ok;
    uiDirty = true;
    return ok;
}

// ------------------------------------------------------------
// Dedicated Core 0 Audio & Wi-Fi Task
// ------------------------------------------------------------
static void audioTaskLoop(void*) {
    if (wifiSsid.length() > 0 && ensureWifiConnected()) {
        WiFi.setSleep(true);
    }

    AudioFileSource* src = nullptr;
    AudioFileSourceBuffer* buf = nullptr;
    void* bufMem = nullptr;
    AudioGeneratorMP3* mp3 = nullptr;
    AudioOutputES8311* out = nullptr;

    auto cleanup = [&]() {
        if (mp3) { if (mp3->isRunning()) mp3->stop(); delete mp3; mp3 = nullptr; }
        if (buf) { delete buf; buf = nullptr; }
        if (bufMem) { free(bufMem); bufMem = nullptr; }
        if (src) { delete src; src = nullptr; }
        if (out) { out->stop(); delete out; out = nullptr; }
        if (WiFi.status() == WL_CONNECTED) WiFi.setSleep(true);
        playingSurah = -1;
    };

    for (;;) {
        AudioCmd cmd = pendingCmd;
        if (cmd != CMD_NONE) {
            pendingCmd = CMD_NONE;
            if (cmd == CMD_STOP || cmd == CMD_PAUSE_TASK) {
                cleanup();
                abortAudioFlag = false;
                audioPaused = false;
                if (audioState != AUDIO_IDLE) { audioState = AUDIO_IDLE; uiDirty = true; }
                audioTaskIdle = true;
                if (cmd == CMD_PAUSE_TASK) {
                    while (wifiPortalActive) vTaskDelay(pdMS_TO_TICKS(50));
                }
                continue;
            }
            if (cmd == CMD_WIFI_RECONNECT) {
                cleanup();
                abortAudioFlag = false;
                audioTaskIdle = false;
                WiFi.disconnect(false);
                if (ensureWifiConnected()) WiFi.setSleep(true);
                audioTaskIdle = true;
                continue;
            }
            if (cmd == CMD_PLAY) {
                int idx = pendingSurahIdx;
                cleanup();
                abortAudioFlag = false;
                audioPaused = false;
                audioTaskIdle = false;

                const SurahMeta& s = SURAHS[idx];
                audioState = AUDIO_CONNECTING;
                playingSurah = idx;
                uiDirty = true;

                // 1. Offline 1-bit SD_MMC first
                char sdPath[32] = "";
                if (sdReady) {
                    snprintf(sdPath, sizeof(sdPath), "/surahs/%03d.mp3", s.number);
                    if (!SD_MMC.exists(sdPath)) {
                        snprintf(sdPath, sizeof(sdPath), "/%03d.mp3", s.number);
                        if (!SD_MMC.exists(sdPath)) sdPath[0] = '\0';
                    }
                }

                bool ok = false;
                if (sdPath[0] != '\0') {
                    auto* sdSrc = new AudioFileSourceSDMMC(sdPath);
                    src = sdSrc;
                    ok = sdSrc->isOpen();
                } else if (ensureWifiConnected() && !abortAudioFlag) {
                    WiFi.setSleep(false);
                    char url[128];
                    snprintf(url, sizeof(url), ALAFASY_URL_FMT, s.number);
                    auto* httpSrc = new AudioFileSourceFastHTTP();
                    src = httpSrc;
                    ok = httpSrc->open(url);
                    if (ok && !abortAudioFlag) {
                        uint32_t bsz = 16384;
                        bufMem = ps_malloc(bsz);
                        if (!bufMem) bufMem = malloc(bsz);
                        if (bufMem) buf = new AudioFileSourceBuffer(src, bufMem, bsz);
                    }
                }

                if (!ok || abortAudioFlag) {
                    bool ab = abortAudioFlag;
                    cleanup();
                    abortAudioFlag = false;
                    audioState = ab ? AUDIO_IDLE : AUDIO_ERROR;
                    uiDirty = true;
                    audioTaskIdle = true;
                    continue;
                }

                out = new AudioOutputES8311();
                out->SetGain(0.65f);
                mp3 = new AudioGeneratorMP3();
                AudioFileSource* feed = buf ? static_cast<AudioFileSource*>(buf) : src;
                if (mp3->begin(feed, out) && !abortAudioFlag) {
                    audioState = AUDIO_PLAYING;
                    uiDirty = true;
                } else {
                    bool ab = abortAudioFlag;
                    cleanup();
                    abortAudioFlag = false;
                    audioState = ab ? AUDIO_IDLE : AUDIO_ERROR;
                    uiDirty = true;
                    audioTaskIdle = true;
                }
                continue;
            }
        }

        if ((audioState == AUDIO_PLAYING || audioState == AUDIO_PAUSED) && mp3) {
            if (abortAudioFlag) {
                cleanup();
                abortAudioFlag = false;
                audioPaused = false;
                audioState = AUDIO_IDLE;
                uiDirty = true;
                audioTaskIdle = true;
            } else if (audioPaused) {
                if (out) out->setPaused(true);
                if (WiFi.status() == WL_CONNECTED) WiFi.setSleep(true);
                vTaskDelay(pdMS_TO_TICKS(25));
            } else {
                if (WiFi.status() == WL_CONNECTED) WiFi.setSleep(false);
                if (out) out->setPaused(false);
                if (!mp3->isRunning() || !mp3->loop()) {
                    cleanup();
                    abortAudioFlag = false;
                    audioPaused = false;
                    audioState = AUDIO_IDLE;
                    uiDirty = true;
                    audioTaskIdle = true;
                } else {
                    if (buf) buf->loop();
                    taskYIELD();
                }
            }
        } else {
            bool w = (WiFi.status() == WL_CONNECTED);
            if (w != wifiConnected) { wifiConnected = w; uiDirty = true; }
            audioTaskIdle = true;
            vTaskDelay(pdMS_TO_TICKS(30));
        }
    }
}

// ------------------------------------------------------------
// 200x200 E-Paper UI Drawing (Hybrid Classic Mushaf + Big Play/Pause)
// ------------------------------------------------------------
static void drawCornerOrnament(int x, int y, int dx, int dy) {
    epd.drawLine(x, y, x + dx * 8, y, true);
    epd.drawLine(x, y, x, y + dy * 8, true);
    int x0 = min(x + dx * 2, x + dx * 4);
    int y0 = min(y + dy * 2, y + dy * 4);
    epd.fillRect(x0, y0, 3, 3, true);
}

static void drawMushafFrame() {
    // Double outer border (2px outer + 1px inner)
    epd.drawRect(3, 3, 194, 194, true);
    epd.drawRect(4, 4, 192, 192, true);
    epd.drawRect(7, 7, 186, 186, true);
    // Geometric Islamic corner motifs
    drawCornerOrnament(10, 10,  1,  1);
    drawCornerOrnament(189, 10, -1,  1);
    drawCornerOrnament(10, 189,  1, -1);
    drawCornerOrnament(189, 189, -1, -1);
}

static void drawBatteryIcon(int x, int y, int pct) {
    epd.drawRect(x, y, 22, 11, true);
    epd.fillRect(x + 22, y + 3, 2, 5, true);
    int w = (pct * 18 + 50) / 100;
    if (w < 1 && pct > 0) w = 1;
    if (w > 18) w = 18;
    if (w > 0) epd.fillRect(x + 2, y + 2, w, 7, true);
}

static void drawWifiIcon(int cx, int cy) {
    // Crisp 1-bit Wi-Fi dot + 2 upper signal arcs
    epd.fillRect(cx - 1, cy + 3, 3, 3, true);
    for (int dx = -4; dx <= 4; dx++) {
        int dy = (dx * dx) / 7;
        epd.setPixel(cx + dx, cy - 1 + dy, true);
    }
    for (int dx = -7; dx <= 7; dx++) {
        int dy = (dx * dx) / 12;
        epd.setPixel(cx + dx, cy - 4 + dy, true);
    }
}

static void drawEqBars(int x, int cy) {
    static const int H[5] = { 5, 11, 7, 13, 6 };
    for (int i = 0; i < 5; i++) {
        epd.fillRect(x + i * 4, cy - H[i] / 2, 3, H[i], true);
    }
}

static void renderPowerOffCover() {
    epd.clearWhite();
    drawMushafFrame();

    // Top ornamental octagon with small diamond center
    epd.drawOctagon(100, 44, 15, true);
    epd.drawOctagon(100, 44, 11, true);
    epd.drawLine(97, 44, 100, 41, true);
    epd.drawLine(100, 41, 103, 44, true);
    epd.drawLine(103, 44, 100, 47, true);
    epd.drawLine(100, 47, 97, 44, true);
    epd.fillRect(99, 43, 3, 3, true);
    epd.drawHLine(24, 44, 54, true);
    epd.drawHLine(122, 44, 54, true);

    // Center calligraphy: القُرْآنُ الكَرِيم
    epd.drawBmpCentered(LBL_QURAN_COVER, 100, 104);

    // Subtle lower rule + reciter name
    epd.drawHLine(36, 148, 128, true);
    epd.drawBmpCentered(LBL_RECITER_COVER, 100, 168);

    epd.flush(true);
}

static void renderSurahCard(bool forceFull = false) {
    const SurahMeta& s = SURAHS[currentSurah];
    AudioState st = audioState;
    int playIdx = playingSurah;

    epd.clearWhite();
    drawMushafFrame();

    // Top bar inside corners: Makki/Madani left | WiFi/SD + Battery right
    const EpdBmp& revBmp = s.isMeccan ? LBL_MAKKI : LBL_MADANI;
    epd.drawBmp(revBmp, 22, 22 - revBmp.height / 2);
    if (sdReady)            epd.drawAscii("SD", 132, 19, 1, true);
    else if (wifiConnected) drawWifiIcon(139, 23);
    drawBatteryIcon(154, 17, batteryPct);

    // Octagonal Surah Number Medallion (cy=43, r=19/15) + flanking rules
    epd.drawOctagon(100, 43, 19, true);
    epd.drawOctagon(100, 43, 15, true);
    epd.drawHLine(22, 43, 53, true);
    epd.drawHLine(125, 43, 53, true);
    const EpdBmp* numDigs = (s.number >= 100) ? SM_DIGITS : MED_DIGITS;
    int numW = epd.measureNumber(s.number, numDigs, 2);
    epd.drawNumber(s.number, 100 - numW / 2, 43, numDigs, 2);

    // Huge Crisp Arabic Surah Name (no "Surah" prefix, cy=92)
    epd.drawBmpCentered(s.nameBmp, 100, 92);

    // Centered Ayah count right below name (cy=135) with flanking rules
    const EpdBmp& unit = (s.ayahs <= 10) ? LBL_AYAT_PLUR : LBL_AYAT_SING;
    int ayW = epd.measureNumber(s.ayahs, SM_DIGITS, 2);
    int gap = 5;
    int totW = ayW + gap + unit.width;
    int ax = 100 - totW / 2;
    epd.drawNumber(s.ayahs, ax, 135, SM_DIGITS, 2);
    epd.drawBmp(unit, ax + ayW + gap, 135 - unit.height / 2);
    int leftRuleW = ax - 32;
    if (leftRuleW > 4) {
        epd.drawHLine(24, 135, leftRuleW, true);
        epd.drawHLine(ax + totW + 8, 135, leftRuleW, true);
    }

    // Big Circular Play / Pause Icon Button (cy=169, r=18) — pure icons, no text!
    const int cx = 100, cy = 169, r = 18;
    if (st == AUDIO_PLAYING && playIdx == currentSurah) {
        // Solid black circle + crisp white Pause bars + flanking equalizer waves
        epd.fillCircle(cx, cy, r, true);
        epd.fillRect(cx - 5, cy - 6, 4, 13, false);
        epd.fillRect(cx + 2, cy - 6, 4, 13, false);
        drawEqBars(46, cy);
        drawEqBars(136, cy);
    } else if (st == AUDIO_PAUSED && playIdx == currentSurah) {
        // Double concentric ring + Play triangle (indicates paused mid-Surah)
        epd.drawCircle(cx, cy, r, true);
        epd.drawCircle(cx, cy, r - 1, true);
        epd.drawCircle(cx, cy, r - 4, true);
        epd.drawPlayTriangle(cx - 4, cy, 12, true);
    } else if (st == AUDIO_CONNECTING && playIdx == currentSurah) {
        // Outlined circle + 3 loading dots
        epd.drawCircle(cx, cy, r, true);
        epd.drawCircle(cx, cy, r - 1, true);
        epd.fillCircle(cx - 7, cy, 2, true);
        epd.fillCircle(cx,     cy, 2, true);
        epd.fillCircle(cx + 7, cy, 2, true);
    } else if (st == AUDIO_ERROR) {
        // Outlined circle + bold X
        epd.drawCircle(cx, cy, r, true);
        epd.drawCircle(cx, cy, r - 1, true);
        for (int o = -1; o <= 1; o++) {
            epd.drawLine(cx - 6 + o, cy - 6, cx + 6 + o, cy + 6, true);
            epd.drawLine(cx + 6 + o, cy - 6, cx - 6 + o, cy + 6, true);
        }
    } else {
        // Idle: clean thick outlined circle + big Play triangle
        epd.drawCircle(cx, cy, r, true);
        epd.drawCircle(cx, cy, r - 1, true);
        epd.drawPlayTriangle(cx - 4, cy, 14, true);
    }

    epd.flush(forceFull);
}

static void renderPortalCard(const char* line) {
    epd.clearWhite();
    epd.fillRect(0, 0, 200, 28, true);
    epd.drawAscii("WI-FI SETUP", 34, 8, 2, false);
    epd.drawAscii("1. Join Wi-Fi:", 14, 46, 1, true);
    epd.drawAscii("Quran-Paper-Setup", 14, 62, 1, true);
    epd.drawAscii("2. Open browser:", 14, 92, 1, true);
    epd.drawAscii("192.168.4.1", 14, 108, 2, true);
    epd.drawHLine(12, 144, 176, true);
    epd.drawAscii(line, 14, 156, 1, true);
    epd.drawAscii("BOOT: Cancel", 14, 178, 1, true);
    epd.flush(true);
}

// ------------------------------------------------------------
// On-Device Wi-Fi Portal ("Quran-Paper-Setup")
// ------------------------------------------------------------
static void stopWifiPortal() {
    if (portalDns)    { portalDns->stop(); delete portalDns; portalDns = nullptr; }
    if (portalServer) { portalServer->stop(); delete portalServer; portalServer = nullptr; }
    WiFi.softAPdisconnect(true);
    wifiPortalActive = false;
}

static void startWifiPortal() {
    wifiPortalActive = true;
    abortAudioFlag = true;
    pendingCmd = CMD_PAUSE_TASK;
    uint32_t t0 = millis();
    while (!audioTaskIdle && (millis() - t0) < 2000) delay(10);

    WiFi.mode(WIFI_AP_STA);
    configureWifiCountrySE();
    WiFi.disconnect(false);
    int n = WiFi.scanNetworks();
    String opts;
    for (int i = 0; i < n && i < 18; i++) {
        String s = WiFi.SSID(i);
        if (s.length() == 0) continue;
        String esc = htmlEscape(s);
        opts += "<option value=\"" + esc + "\">" + esc + " (" + String(WiFi.RSSI(i)) + " dBm)</option>";
    }
    WiFi.scanDelete();

    WiFi.softAP("Quran-Paper-Setup");
    delay(150);
    portalDns = new DNSServer();
    portalDns->start(53, "*", WiFi.softAPIP());
    portalServer = new WebServer(80);
    portalGotCreds = false;

    String page =
        "<!doctype html><html><head><meta name='viewport' content='width=device-width,initial-scale=1'>"
        "<title>Quran Paper Wi-Fi</title>"
        "<style>body{font-family:sans-serif;background:#f7f6f2;color:#111;max-width:420px;margin:24px auto;padding:0 16px}"
        "select,input,button{width:100%;padding:12px;margin-top:8px;border-radius:8px;border:1px solid #bbb;font-size:16px;box-sizing:border-box}"
        "button{background:#111;color:#fff;border:none;font-weight:bold;margin-top:18px}</style></head>"
        "<body><h2>Quran e-Paper Wi-Fi</h2><form method='POST' action='/save'>"
        "<label>2.4 GHz Network</label><select onchange=\"document.getElementById('s').value=this.value\">"
        "<option value=''>-- Choose network --</option>" + opts + "</select>"
        "<label>Wi-Fi Name (SSID)</label><input id='s' name='ssid' value='" + htmlEscape(wifiSsid) + "' required>"
        "<label>Password</label><input name='pass' type='password' placeholder='Password'>"
        "<button type='submit'>Save &amp; Connect</button></form></body></html>";

    portalServer->on("/", HTTP_GET, [page]() { portalServer->send(200, "text/html; charset=utf-8", page); });
    portalServer->on("/save", HTTP_POST, []() {
        portalSavedSsid = portalServer->arg("ssid");
        portalSavedPass = portalServer->arg("pass");
        portalSavedSsid.trim();
        portalGotCreds = (portalSavedSsid.length() > 0);
        portalServer->send(200, "text/html; charset=utf-8",
            "<!doctype html><html><body style='font-family:sans-serif;padding:30px;text-align:center'>"
            "<h2>Saved!</h2><p>Connecting e-Paper to Wi-Fi now.</p></body></html>");
    });
    portalServer->onNotFound([page]() { portalServer->send(200, "text/html; charset=utf-8", page); });
    portalServer->begin();

    renderPortalCard("Join from your phone");
}

static void cleanPowerOff(bool manual, bool blankWhite = false) {
    abortAudioFlag = true;
    pendingCmd = CMD_STOP;
    delay(120);
    saveStateToNvs();
    audioState = AUDIO_IDLE;
    if (blankWhite)  { epd.clearWhite(); epd.flush(true); }
    else if (manual) renderPowerOffCover(); // Mushaf cover (القرآن الكريم) on manual power-off!
    else             renderSurahCard(true); // Crisp full-refresh card on idle
    epd.powerDownForOff();
    digitalWrite(PIN_AUDIO_PA, LOW);
    digitalWrite(PIN_AUDIO_PWR, HIGH);
    delay(50);

    // Cut battery power latch -> 0 mA when running on battery!
    digitalWrite(PIN_VBAT_HOLD, LOW);
    delay(150);

    // Still running after 150 ms => USB-C power is connected!
    if (!manual) {
        // On USB-C idle timeout: stay awake & responsive (Wi-Fi stays in modem sleep)
        digitalWrite(PIN_VBAT_HOLD, HIGH);
        epd.wakeWithoutFlash();
        idleOffChecked = true;
        lastActivityMs = millis();
        return;
    }

    // Manual power-off while on USB-C: wait for button release, then deep sleep waking on EITHER button
    while (digitalRead(PIN_BTN_PWR) == LOW || digitalRead(PIN_BTN_BOOT) == LOW) delay(20);
    rtc_gpio_pullup_en((gpio_num_t)PIN_BTN_BOOT);
    rtc_gpio_pulldown_dis((gpio_num_t)PIN_BTN_BOOT);
    rtc_gpio_pullup_en((gpio_num_t)PIN_BTN_PWR);
    rtc_gpio_pulldown_dis((gpio_num_t)PIN_BTN_PWR);
    esp_sleep_enable_ext1_wakeup((1ULL << PIN_BTN_BOOT) | (1ULL << PIN_BTN_PWR), ESP_EXT1_WAKEUP_ANY_LOW);
    esp_deep_sleep_start();
}

// ------------------------------------------------------------
// Setup & Core 1 Main Loop
// ------------------------------------------------------------
void setup() {
    // 1. Latch battery power ON immediately!
    pinMode(PIN_VBAT_HOLD, OUTPUT);
    digitalWrite(PIN_VBAT_HOLD, HIGH);

    // Keep LED and audio rails OFF until needed
    pinMode(PIN_LED, OUTPUT);
    digitalWrite(PIN_LED, LOW);
    pinMode(PIN_AUDIO_PA, OUTPUT);
    digitalWrite(PIN_AUDIO_PA, LOW);
    pinMode(PIN_AUDIO_PWR, OUTPUT);
    digitalWrite(PIN_AUDIO_PWR, HIGH);

    pinMode(PIN_BTN_BOOT, INPUT_PULLUP);
    pinMode(PIN_BTN_PWR,  INPUT_PULLUP);

    Serial.begin(115200);
    Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);

    // Optional 1-bit SD_MMC microSD init
    SD_MMC.setPins(PIN_SD_CLK, PIN_SD_CMD, PIN_SD_D0);
    sdReady = SD_MMC.begin("/sdcard", true);

    loadStateAndWifi();

    analogSetPinAttenuation(PIN_BAT_ADC, ADC_11db);
    batteryPct = readBatteryPercent();
    lastBatteryPoll = millis();
    lastActivityMs = millis();

    // Init e-paper and render initial Surah card immediately!
    epd.begin();
    renderSurahCard(true);

    // Wait for PWR button release if user held it to power on
    uint32_t t0 = millis();
    while (digitalRead(PIN_BTN_PWR) == LOW && (millis() - t0) < 1500) delay(20);

    // Start Core 0 audio & Wi-Fi task
    xTaskCreatePinnedToCore(audioTaskLoop, "audio_task", 8192, nullptr, 2, nullptr, 0);
}

void loop() {
    // Optional USB serial commands: 'W' = blank white + power off, 'C' = Mushaf cover + power off
    if (Serial.available()) {
        int ch = Serial.read();
        if (ch == 'W') { Serial.println("OFF_WHITE"); Serial.flush(); cleanPowerOff(true, true); }
        else if (ch == 'C') { Serial.println("OFF_COVER"); Serial.flush(); cleanPowerOff(true, false); }
    }

    // Handle Wi-Fi Setup Portal if open
    if (wifiPortalActive) {
        if (portalDns) portalDns->processNextRequest();
        if (portalServer) portalServer->handleClient();
        if (portalGotCreds) {
            delay(350);
            stopWifiPortal();
            saveWifiToNvs(portalSavedSsid, portalSavedPass);
            pendingCmd = CMD_WIFI_RECONNECT;
            renderSurahCard(true);
            lastActivityMs = millis();
            return;
        }
        if (digitalRead(PIN_BTN_BOOT) == LOW) {
            while (digitalRead(PIN_BTN_BOOT) == LOW) delay(20);
            stopWifiPortal();
            renderSurahCard(true);
            lastActivityMs = millis();
            return;
        }
        delay(5);
        return;
    }

    // Apply e-paper redraws requested by Core 0 (WiFi status / audio state)
    if (uiDirty) {
        uiDirty = false;
        if (audioState == AUDIO_ERROR) errorClearAt = millis() + 2500;
        renderSurahCard(false);
    }
    if (audioState == AUDIO_ERROR && errorClearAt > 0 && millis() >= errorClearAt) {
        errorClearAt = 0;
        audioState = AUDIO_IDLE;
        renderSurahCard(false);
    }

    // Poll battery every 30s when not actively streaming
    uint32_t now = millis();
    if (audioState != AUDIO_PLAYING && (now - lastBatteryPoll) > 30000) {
        lastBatteryPoll = now;
        int pct = readBatteryPercent();
        if (abs(pct - batteryPct) >= 5) {
            batteryPct = pct;
            renderSurahCard(false);
        }
    }

    // Keep idle timer fresh while playing/paused/connecting
    if (audioState != AUDIO_IDLE) {
        lastActivityMs = now;
        idleOffChecked = false;
    }

    // Auto power-off after 15 min idle on battery (stays awake & instant on USB-C)
    if (audioState == AUDIO_IDLE && !idleOffChecked && (now - lastActivityMs) > IDLE_AUTO_OFF_MS) {
        cleanPowerOff(false);
    }

    // Read physical buttons (BOOT = GPIO 0, PWR = GPIO 18)
    bool bootDown = (digitalRead(PIN_BTN_BOOT) == LOW);
    bool pwrDown  = (digitalRead(PIN_BTN_PWR)  == LOW);

    // Hold BOTH BOOT + PWR (~0.8s) -> Open Wi-Fi Setup Portal
    static uint32_t bothSince = 0;
    if (bootDown && pwrDown) {
        if (bothSince == 0) bothSince = now;
        if ((now - bothSince) > 800) {
            bothSince = 0;
            startWifiPortal();
            return;
        }
        delay(20);
        return;
    } else {
        bothSince = 0;
    }

    // --- BOOT Button: Tap = Next Surah (+1), Hold (~0.55s) = Previous Surah (-1) ---
    static bool prevBoot = false;
    static uint32_t bootSince = 0;
    static bool bootLongFired = false;
    if (bootDown && !prevBoot) {
        bootSince = now;
        bootLongFired = false;
        lastActivityMs = now;
        idleOffChecked = false;
    } else if (bootDown && !bootLongFired && (now - bootSince) > 550) {
        bootLongFired = true;
        currentSurah = (currentSurah + 113) % 114; // Previous Surah
        saveStateToNvs();
        renderSurahCard(false);
        lastActivityMs = now;
    } else if (!bootDown && prevBoot) {
        if (!bootLongFired && (now - bootSince) > 40) {
            currentSurah = (currentSurah + 1) % 114; // Next Surah
            saveStateToNvs();
            renderSurahCard(false);
            lastActivityMs = now;
        }
    }
    prevBoot = bootDown;

    // --- PWR Button: Tap = Play/Pause/Resume, Hold (~1.8s) = Clean Power Off ---
    static bool prevPwr = false;
    static uint32_t pwrSince = 0;
    static bool pwrLongFired = false;
    if (pwrDown && !prevPwr) {
        pwrSince = now;
        pwrLongFired = false;
        lastActivityMs = now;
        idleOffChecked = false;
    } else if (pwrDown && !pwrLongFired && (now - pwrSince) > 1800) {
        pwrLongFired = true;
        cleanPowerOff(true);
    } else if (!pwrDown && prevPwr) {
        if (!pwrLongFired && (now - pwrSince) > 40) {
            lastActivityMs = now;
            AudioState st = audioState;
            if (st == AUDIO_PLAYING && playingSurah == currentSurah) {
                audioPaused = true;
                audioState = AUDIO_PAUSED;
                renderSurahCard(false);
            } else if (st == AUDIO_PAUSED && playingSurah == currentSurah) {
                audioPaused = false;
                audioState = AUDIO_PLAYING;
                renderSurahCard(false);
            } else if (st == AUDIO_CONNECTING && playingSurah == currentSurah) {
                abortAudioFlag = true;
                pendingCmd = CMD_STOP;
                audioState = AUDIO_IDLE;
                renderSurahCard(false);
            } else {
                audioPaused = false;
                abortAudioFlag = true;
                pendingSurahIdx = currentSurah;
                pendingCmd = CMD_PLAY;
                audioState = AUDIO_CONNECTING;
                playingSurah = currentSurah;
                renderSurahCard(false);
            }
        }
    }
    prevPwr = pwrDown;

    delay(15);
}
