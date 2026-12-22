# Waveshare 1.54" E-Paper Quran Player

A pocket Mushaf-style Arabic Quran Surah explorer and Mishary Rashid Alafasy audio player for the **Waveshare ESP32-S3-ePaper-1.54** (200x200 1-bit e-ink display + ES8311 audio codec + onboard speaker).

![UI Preview](assets/epd_preview.png)

## Features
- **Classic Mushaf 1-bit E-Ink UI:** Double hairline frame with corner ornaments, octagonal Surah number medallion (`1`-`114`), crisp Arabic Surah names with harakat (pre-rendered from **Amiri-Bold** into `include/arabic_epd_assets.h`), Makki/Madani badge, and always-visible ayah count.
- **Big Circular Play / Pause Icon Controls:** Clean icon-only audio state (Play triangle, loading dots, solid black Pause circle with soundwave bars, double-ring Paused state).
- **Mishary Rashid Alafasy Audio (ES8311 I2S Codec):** Plays offline from a FAT32 microSD card (`/surahs/001.mp3` .. `/surahs/114.mp3`), falling back to 128 kbps Wi-Fi streaming with instant HTTP Range ID3v2 skip.
- **Dual-Core FreeRTOS Architecture:** Core 1 handles the e-paper display, debounced buttons, and power management while Core 0 handles Wi-Fi and MP3 decoding so buttons stay responsive during playback.
- **On-Device Wi-Fi Setup Portal:** Hold `BOOT + PWR` (~0.8s) to start the `Quran-Paper-Setup` hotspot (`http://192.168.4.1`), pick any 2.4 GHz network (EU/ETSI channels 1-13 enabled), and save credentials to NVS flash.
- **Zero-Power E-Paper Cover:** Holding `PWR` (~1.8s) renders a crisp `القُرْآنُ الكَرِيم` Mushaf cover and cuts the `GPIO 17` battery power latch to 0 mA (on USB-C, enters deep sleep waking on either `BOOT` or `PWR`).

## Controls (Kid-Friendly Tap-Only UI)
The bottom action bar on the Surah card shows 5 icons (`<` Prev, `>` Next, `Play/Pause`, `#` Jump 1-114, `Volume`):

| Action | Control |
| :--- | :--- |
| **Move Highlight Forward** | Tap `BOOT` |
| **Move Highlight Back** | Hold `BOOT` (~0.55s, optional) |
| **Press Highlighted Icon / Tile** | Tap `PWR` |
| **Jump Across 1-114** | Highlight `#` -> Tap `PWR` -> Pick decade (`1-10` .. `111-114`) |
| **Adjust Volume (4 Levels, Live)** | Highlight `Volume` -> Tap `PWR` (saved to NVS) |
| **Power Off (Mushaf Cover)** | Hold `PWR` (~2.5s) |
| **Wi-Fi Setup Portal** | Hold `BOOT + PWR` (~0.8s) |

## Optional Pre-Configured Wi-Fi
You can configure Wi-Fi directly on the device using the built-in portal (saved to NVS), or optionally create a gitignored `include/wifi_secrets.h` before building:
```cpp
#pragma once
#define DEFAULT_WIFI_SSID_VALUE "Your-2.4GHz-SSID"
#define DEFAULT_WIFI_PASS_VALUE "Your-Password"
```
You can also place a `/wifi.txt` file (line 1: SSID, line 2: password) on the microSD card.

## Local PC Simulator (Preview Without Flashing)
Preview UI and button changes in your browser in ~0.3s on save using the exact same C++ drawing code (`include/epd_canvas.h` + `include/quran_ui.h`):
```bash
./sim/run.sh
```
Then open `http://127.0.0.1:4154`. Edit `include/quran_ui.h` or `include/epd_canvas.h` and save to see live hot-reload updates (requires only `python3` and `g++` or `clang++`).

## Build & Flash
```bash
uvx --from platformio pio run
uvx --from platformio pio run -t upload
```
Or flash only the app partition (preserving saved NVS Wi-Fi credentials and last Surah):
```bash
uvx esptool --chip esp32s3 --port /dev/ttyACM0 --baud 921600 \
  write-flash -z --flash-mode dio --flash-freq 80m --flash-size 8MB \
  0x10000 .pio/build/waveshare_epaper_154/firmware.bin
```

## Regenerating Arabic Bitmaps
Download `Amiri-Bold.ttf` into `assets/Amiri-Bold.ttf` and run:
```bash
uv run --with pillow python3 scripts/generate_epd_assets.py
```
