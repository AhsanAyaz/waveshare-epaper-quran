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
#include "quran_ui.h"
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

Epd1in54 epd;
Preferences prefs;

// Shared state between Core 1 (UI / Buttons) and Core 0 (Audio / Wi-Fi)
static volatile AudioState audioState = AUDIO_IDLE;
volatile bool audioPaused = false;
volatile bool abortAudioFlag = false;
volatile int volumeLevel = 2; // 0..3 (persisted in NVS)
volatile bool volumeDirty = false;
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
static UiMode uiMode = UI_CARD;
static UiFocus uiFocus = FOCUS_PLAY;
static int jumpCursor = 0;   // 0..11 decades, 12 = Back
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
    prefs.putInt("vol", (int)volumeLevel);
    prefs.end();
}

static void loadStateAndWifi() {
    prefs.begin("qpaper", true);
    int savedSurah = prefs.getInt("surah", 0);
    if (savedSurah >= 0 && savedSurah < 114) currentSurah = savedSurah;
    int savedVol = prefs.getInt("vol", 2);
    if (savedVol >= 0 && savedVol < VOLUME_LEVELS) volumeLevel = savedVol;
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
                volumeDirty = false;
                out->setVolumeLevel(volumeLevel);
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
            if (volumeDirty && out) {
                volumeDirty = false;
                out->setVolumeLevel(volumeLevel);
            }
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
// 200x200 E-Paper UI Wrappers (shared renderer in include/quran_ui.h)
// ------------------------------------------------------------
static void renderPowerOffCover() {
    QuranUI::drawPowerOffCover(epd);
    epd.flush(true);
}

static void renderSurahCard(bool forceFull = false) {
    QuranUiState ui;
    ui.currentSurah  = currentSurah;
    ui.playingSurah  = playingSurah;
    ui.audioState    = audioState;
    ui.sdReady       = sdReady;
    ui.wifiConnected = wifiConnected;
    ui.batteryPct    = batteryPct;
    ui.uiMode        = uiMode;
    ui.focus         = uiFocus;
    ui.jumpCursor    = jumpCursor;
    ui.volumeLevel   = (int)volumeLevel;
    QuranUI::drawSurahCard(epd, ui);
    epd.flush(forceFull);
}

static void renderPortalCard(const char* line) {
    QuranUI::drawPortalCard(epd, line);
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
    uiMode = UI_CARD;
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

    // --- BOOT Button: Tap = Move highlight forward, Hold (~0.55s) = Move highlight back ---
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
        if (uiMode == UI_JUMP_GRID) {
            jumpCursor = (jumpCursor + JUMP_TILE_COUNT - 1) % JUMP_TILE_COUNT;
        } else {
            uiFocus = (UiFocus)(((int)uiFocus + FOCUS_COUNT - 1) % FOCUS_COUNT);
        }
        renderSurahCard(false);
        lastActivityMs = now;
    } else if (!bootDown && prevBoot) {
        if (!bootLongFired && (now - bootSince) > 40) {
            if (uiMode == UI_JUMP_GRID) {
                jumpCursor = (jumpCursor + 1) % JUMP_TILE_COUNT;
            } else {
                uiFocus = (UiFocus)(((int)uiFocus + 1) % FOCUS_COUNT);
            }
            renderSurahCard(false);
            lastActivityMs = now;
        }
    }
    prevBoot = bootDown;

    // --- PWR Button: Tap = Press highlighted icon/tile, Hold (~2.5s) = Clean Power Off ---
    static bool prevPwr = false;
    static uint32_t pwrSince = 0;
    static bool pwrLongFired = false;
    if (pwrDown && !prevPwr) {
        pwrSince = now;
        pwrLongFired = false;
        lastActivityMs = now;
        idleOffChecked = false;
    } else if (pwrDown && !pwrLongFired && (now - pwrSince) > 2500) {
        pwrLongFired = true;
        cleanPowerOff(true);
    } else if (!pwrDown && prevPwr) {
        if (!pwrLongFired && (now - pwrSince) > 40) {
            lastActivityMs = now;
            if (uiMode == UI_JUMP_GRID) {
                if (jumpCursor < 12) {
                    currentSurah = jumpCursor * 10;
                    if (currentSurah > 113) currentSurah = 113;
                    uiMode = UI_CARD;
                    uiFocus = FOCUS_NEXT; // Ready to step forward through the chosen decade
                    saveStateToNvs();
                    renderSurahCard(false);
                } else {
                    uiMode = UI_CARD;
                    uiFocus = FOCUS_PLAY;
                    renderSurahCard(false);
                }
            } else if (uiFocus == FOCUS_PREV) {
                currentSurah = (currentSurah + 113) % 114;
                saveStateToNvs();
                renderSurahCard(false);
            } else if (uiFocus == FOCUS_NEXT) {
                currentSurah = (currentSurah + 1) % 114;
                saveStateToNvs();
                renderSurahCard(false);
            } else if (uiFocus == FOCUS_JUMP) {
                uiMode = UI_JUMP_GRID;
                jumpCursor = 0; // Always start at 1-10 for predictability
                renderSurahCard(false);
            } else if (uiFocus == FOCUS_VOL) {
                volumeLevel = (volumeLevel + 1) % VOLUME_LEVELS;
                volumeDirty = true;
                saveStateToNvs();
                renderSurahCard(false);
            } else {
                // FOCUS_PLAY: Play / Pause / Resume / Cancel Connecting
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
    }
    prevPwr = pwrDown;

    delay(15);
}
