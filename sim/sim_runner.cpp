// Native PC simulator runner for Waveshare ESP32-S3-ePaper-1.54
// Compiles and executes the EXACT same C++ drawing code (epd_canvas.h + quran_ui.h)
// as the ESP32-S3 firmware, streaming the 5,000-byte 1-bit framebuffer as JSON lines.

#define EPD_SIMULATOR 1

#include <iostream>
#include <sstream>
#include <string>
#include <cstring>
#include <cstdlib>

#include "arabic_epd_assets.h"
#include "epd_canvas.h"
#include "quran_ui.h"

namespace {

enum ScreenMode {
    SCREEN_CARD = 0,
    SCREEN_OFF_COVER = 1,
    SCREEN_PORTAL = 2,
    SCREEN_BLANK_WHITE = 3
};

static std::string base64Encode(const uint8_t* data, size_t len) {
    static const char* TBL = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((len + 2) / 3) * 4);
    for (size_t i = 0; i < len; i += 3) {
        uint32_t v = ((uint32_t)data[i]) << 16;
        if (i + 1 < len) v |= ((uint32_t)data[i + 1]) << 8;
        if (i + 2 < len) v |= ((uint32_t)data[i + 2]);
        out.push_back(TBL[(v >> 18) & 0x3F]);
        out.push_back(TBL[(v >> 12) & 0x3F]);
        out.push_back((i + 1 < len) ? TBL[(v >> 6) & 0x3F] : '=');
        out.push_back((i + 2 < len) ? TBL[v & 0x3F] : '=');
    }
    return out;
}

static const char* screenName(ScreenMode m) {
    switch (m) {
        case SCREEN_CARD:        return "card";
        case SCREEN_OFF_COVER:   return "off";
        case SCREEN_PORTAL:      return "portal";
        case SCREEN_BLANK_WHITE: return "white";
    }
    return "card";
}

static const char* audioName(AudioState a) {
    switch (a) {
        case AUDIO_IDLE:       return "idle";
        case AUDIO_CONNECTING: return "connecting";
        case AUDIO_PLAYING:    return "playing";
        case AUDIO_PAUSED:     return "paused";
        case AUDIO_ERROR:      return "error";
    }
    return "idle";
}

static const char* focusName(UiFocus f) {
    switch (f) {
        case FOCUS_PREV: return "prev";
        case FOCUS_NEXT: return "next";
        case FOCUS_PLAY: return "play";
        case FOCUS_JUMP: return "jump";
        case FOCUS_VOL:  return "vol";
        default:         return "play";
    }
}

struct SimApp {
    EpdCanvas canvas;
    QuranUiState ui;
    ScreenMode screen = SCREEN_CARD;
    int partialCount = 0;

    SimApp() {
        ui.currentSurah = 0;
        ui.playingSurah = -1;
        ui.audioState = AUDIO_IDLE;
        ui.wifiConnected = true;
        ui.sdReady = false;
        ui.batteryPct = 85;
        ui.uiMode = UI_CARD;
        ui.focus = FOCUS_PLAY;
        ui.jumpCursor = 0;
        ui.volumeLevel = 2;
    }

    void renderAndEmit(bool forceFull) {
        bool didFull = forceFull || (partialCount >= 10);
        if (screen == SCREEN_OFF_COVER) {
            QuranUI::drawPowerOffCover(canvas);
            didFull = true;
        } else if (screen == SCREEN_PORTAL) {
            QuranUI::drawPortalCard(canvas, "Join from your phone");
            didFull = true;
        } else if (screen == SCREEN_BLANK_WHITE) {
            canvas.clearWhite();
            didFull = true;
        } else {
            QuranUI::drawSurahCard(canvas, ui);
        }

        if (didFull) partialCount = 0;
        else partialCount++;

        const SurahMeta& s = SURAHS[ui.currentSurah];
        std::string b64 = base64Encode(canvas.fb, EPD_BUF_SIZE);
        std::cout
            << "{"
            << "\"surah\":" << ui.currentSurah << ","
            << "\"surahNum\":" << (int)s.number << ","
            << "\"ayahs\":" << (int)s.ayahs << ","
            << "\"meccan\":" << (s.isMeccan ? "true" : "false") << ","
            << "\"screen\":\"" << screenName(screen) << "\","
            << "\"uiMode\":\"" << (ui.uiMode == UI_JUMP_GRID ? "jump" : "card") << "\","
            << "\"uiModeCode\":" << (int)ui.uiMode << ","
            << "\"focus\":\"" << focusName(ui.focus) << "\","
            << "\"focusCode\":" << (int)ui.focus << ","
            << "\"jumpCursor\":" << ui.jumpCursor << ","
            << "\"volume\":" << ui.volumeLevel << ","
            << "\"audio\":\"" << audioName(ui.audioState) << "\","
            << "\"audioCode\":" << (int)ui.audioState << ","
            << "\"playingSurah\":" << ui.playingSurah << ","
            << "\"wifi\":" << (ui.wifiConnected ? "true" : "false") << ","
            << "\"sd\":" << (ui.sdReady ? "true" : "false") << ","
            << "\"battery\":" << ui.batteryPct << ","
            << "\"refresh\":\"" << (didFull ? "full" : "partial") << "\","
            << "\"partialCount\":" << partialCount << ","
            << "\"fb_b64\":\"" << b64 << "\""
            << "}\n" << std::flush;
    }

    void handleAction(const std::string& act) {
        if (act == "BOOT_TAP") {
            if (screen != SCREEN_CARD) {
                screen = SCREEN_CARD;
                ui.uiMode = UI_CARD;
                renderAndEmit(true);
                return;
            }
            if (ui.uiMode == UI_JUMP_GRID) {
                ui.jumpCursor = (ui.jumpCursor + 1) % JUMP_TILE_COUNT;
            } else {
                ui.focus = (UiFocus)(((int)ui.focus + 1) % FOCUS_COUNT);
            }
            renderAndEmit(false);
        } else if (act == "BOOT_HOLD") {
            if (screen != SCREEN_CARD) {
                screen = SCREEN_CARD;
                ui.uiMode = UI_CARD;
                renderAndEmit(true);
                return;
            }
            if (ui.uiMode == UI_JUMP_GRID) {
                ui.jumpCursor = (ui.jumpCursor + JUMP_TILE_COUNT - 1) % JUMP_TILE_COUNT;
            } else {
                ui.focus = (UiFocus)(((int)ui.focus + FOCUS_COUNT - 1) % FOCUS_COUNT);
            }
            renderAndEmit(false);
        } else if (act == "PWR_TAP") {
            if (screen == SCREEN_OFF_COVER || screen == SCREEN_BLANK_WHITE) {
                screen = SCREEN_CARD;
                ui.uiMode = UI_CARD;
                renderAndEmit(true);
                return;
            }
            if (screen == SCREEN_PORTAL) {
                renderAndEmit(false);
                return;
            }
            if (ui.uiMode == UI_JUMP_GRID) {
                if (ui.jumpCursor < 12) {
                    ui.currentSurah = ui.jumpCursor * 10;
                    if (ui.currentSurah > 113) ui.currentSurah = 113;
                    ui.uiMode = UI_CARD;
                    ui.focus = FOCUS_NEXT;
                } else {
                    ui.uiMode = UI_CARD;
                    ui.focus = FOCUS_PLAY;
                }
                renderAndEmit(false);
                return;
            }
            if (ui.focus == FOCUS_PREV) {
                ui.currentSurah = (ui.currentSurah + 113) % 114;
            } else if (ui.focus == FOCUS_NEXT) {
                ui.currentSurah = (ui.currentSurah + 1) % 114;
            } else if (ui.focus == FOCUS_JUMP) {
                ui.uiMode = UI_JUMP_GRID;
                ui.jumpCursor = 0;
            } else if (ui.focus == FOCUS_VOL) {
                ui.volumeLevel = (ui.volumeLevel + 1) % VOLUME_LEVELS;
            } else {
                // FOCUS_PLAY
                if (ui.audioState == AUDIO_PLAYING && ui.playingSurah == ui.currentSurah) {
                    ui.audioState = AUDIO_PAUSED;
                } else if (ui.audioState == AUDIO_PAUSED && ui.playingSurah == ui.currentSurah) {
                    ui.audioState = AUDIO_PLAYING;
                } else if (ui.audioState == AUDIO_CONNECTING && ui.playingSurah == ui.currentSurah) {
                    ui.audioState = AUDIO_IDLE;
                    ui.playingSurah = -1;
                } else {
                    if (!ui.wifiConnected && !ui.sdReady) {
                        ui.audioState = AUDIO_ERROR;
                        ui.playingSurah = -1;
                    } else {
                        ui.playingSurah = ui.currentSurah;
                        ui.audioState = AUDIO_PLAYING;
                    }
                }
            }
            renderAndEmit(false);
        } else if (act == "SURAH_NEXT") {
            if (screen != SCREEN_CARD) screen = SCREEN_CARD;
            ui.uiMode = UI_CARD;
            ui.currentSurah = (ui.currentSurah + 1) % 114;
            renderAndEmit(false);
        } else if (act == "SURAH_PREV") {
            if (screen != SCREEN_CARD) screen = SCREEN_CARD;
            ui.uiMode = UI_CARD;
            ui.currentSurah = (ui.currentSurah + 113) % 114;
            renderAndEmit(false);
        } else if (act == "PWR_HOLD") {
            ui.audioState = AUDIO_IDLE;
            ui.playingSurah = -1;
            ui.uiMode = UI_CARD;
            screen = SCREEN_OFF_COVER;
            renderAndEmit(true);
        } else if (act == "BOTH_HOLD") {
            ui.audioState = AUDIO_IDLE;
            ui.playingSurah = -1;
            ui.uiMode = UI_CARD;
            screen = SCREEN_PORTAL;
            renderAndEmit(true);
        } else if (act == "BLANK_OFF") {
            ui.audioState = AUDIO_IDLE;
            ui.playingSurah = -1;
            ui.uiMode = UI_CARD;
            screen = SCREEN_BLANK_WHITE;
            renderAndEmit(true);
        } else if (act == "FULL_REFRESH") {
            renderAndEmit(true);
        } else {
            renderAndEmit(false);
        }
    }

    void handleSet(const std::string& key, const std::string& val) {
        bool full = false;
        if (key == "surah") {
            int idx = std::atoi(val.c_str());
            if (idx < 0) idx = 0;
            if (idx > 113) idx = 113;
            ui.currentSurah = idx;
            ui.uiMode = UI_CARD;
            if (screen != SCREEN_CARD) { screen = SCREEN_CARD; full = true; }
        } else if (key == "audio") {
            if (val == "idle" || val == "0") {
                ui.audioState = AUDIO_IDLE; ui.playingSurah = -1;
            } else if (val == "connecting" || val == "1") {
                ui.audioState = AUDIO_CONNECTING; ui.playingSurah = ui.currentSurah;
            } else if (val == "playing" || val == "2") {
                ui.audioState = AUDIO_PLAYING; ui.playingSurah = ui.currentSurah;
            } else if (val == "paused" || val == "3") {
                ui.audioState = AUDIO_PAUSED; ui.playingSurah = ui.currentSurah;
            } else if (val == "error" || val == "4") {
                ui.audioState = AUDIO_ERROR; ui.playingSurah = -1;
            }
            if (screen != SCREEN_CARD) { screen = SCREEN_CARD; full = true; }
        } else if (key == "uiMode") {
            if (val == "jump" || val == "1") {
                ui.uiMode = UI_JUMP_GRID;
                ui.jumpCursor = 0;
            } else {
                ui.uiMode = UI_CARD;
            }
            if (screen != SCREEN_CARD) { screen = SCREEN_CARD; full = true; }
        } else if (key == "focus") {
            int f = std::atoi(val.c_str());
            if (f < 0) f = 0;
            if (f >= FOCUS_COUNT) f = FOCUS_COUNT - 1;
            ui.focus = (UiFocus)f;
            ui.uiMode = UI_CARD;
            if (screen != SCREEN_CARD) { screen = SCREEN_CARD; full = true; }
        } else if (key == "volume") {
            int v = std::atoi(val.c_str());
            if (v < 0) v = 0;
            if (v >= VOLUME_LEVELS) v = VOLUME_LEVELS - 1;
            ui.volumeLevel = v;
        } else if (key == "wifi") {
            ui.wifiConnected = (val == "1" || val == "true");
        } else if (key == "sd") {
            ui.sdReady = (val == "1" || val == "true");
        } else if (key == "battery") {
            int b = std::atoi(val.c_str());
            if (b < 0) b = 0;
            if (b > 100) b = 100;
            ui.batteryPct = b;
        } else if (key == "screen") {
            if (val == "card")        { screen = SCREEN_CARD; ui.uiMode = UI_CARD; full = true; }
            else if (val == "off")    { screen = SCREEN_OFF_COVER; ui.audioState = AUDIO_IDLE; ui.playingSurah = -1; full = true; }
            else if (val == "portal") { screen = SCREEN_PORTAL; ui.audioState = AUDIO_IDLE; ui.playingSurah = -1; full = true; }
            else if (val == "white")  { screen = SCREEN_BLANK_WHITE; ui.audioState = AUDIO_IDLE; ui.playingSurah = -1; full = true; }
        } else if (key == "playingSurah") {
            ui.playingSurah = std::atoi(val.c_str());
        }
        renderAndEmit(full);
    }
};

} // namespace

int main() {
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);

    SimApp app;
    std::string line;
    while (std::getline(std::cin, line)) {
        if (line.empty()) continue;
        std::istringstream iss(line);
        std::string cmd;
        iss >> cmd;
        if (cmd == "QUIT") {
            break;
        } else if (cmd == "STATE") {
            app.renderAndEmit(true);
        } else if (cmd == "ACTION") {
            std::string act;
            iss >> act;
            app.handleAction(act);
        } else if (cmd == "SET") {
            std::string key, val;
            iss >> key >> val;
            app.handleSet(key, val);
        } else if (cmd == "RESTORE") {
            // Restore full state silently after hot-reload, then emit 1 crisp frame
            int surah = 0, playSurah = -1, audioCode = 0, bat = 85;
            int wifi = 1, sd = 0;
            int uiModeCode = 0, focusCode = (int)FOCUS_PLAY, jumpCursor = 0, vol = 2;
            std::string scr = "card";
            iss >> surah >> playSurah >> audioCode >> wifi >> sd >> bat >> scr
                >> uiModeCode >> focusCode >> jumpCursor >> vol;
            app.ui.currentSurah = (surah >= 0 && surah < 114) ? surah : 0;
            app.ui.playingSurah = playSurah;
            app.ui.audioState = (AudioState)audioCode;
            app.ui.wifiConnected = (wifi != 0);
            app.ui.sdReady = (sd != 0);
            app.ui.batteryPct = bat;
            app.ui.uiMode = (uiModeCode == 1) ? UI_JUMP_GRID : UI_CARD;
            app.ui.focus = (focusCode >= 0 && focusCode < FOCUS_COUNT) ? (UiFocus)focusCode : FOCUS_PLAY;
            app.ui.jumpCursor = (jumpCursor >= 0 && jumpCursor < JUMP_TILE_COUNT) ? jumpCursor : 0;
            app.ui.volumeLevel = (vol >= 0 && vol < VOLUME_LEVELS) ? vol : 2;
            if (scr == "off") app.screen = SCREEN_OFF_COVER;
            else if (scr == "portal") app.screen = SCREEN_PORTAL;
            else if (scr == "white") app.screen = SCREEN_BLANK_WHITE;
            else app.screen = SCREEN_CARD;
            app.renderAndEmit(true);
        }
    }
    return 0;
}
