# Waveshare 1.54" E-Paper Local Simulator Design

## Intent & Why
Iterating on the Waveshare ESP32-S3-ePaper-1.54 UI currently requires a ~10s PlatformIO compile plus ~7s USB flashing for every visual or interaction tweak. A local C++ simulator lets us preview the exact 200x200 1-bit e-paper output and button flows in ~0.3s on save, without flashing hardware until ready.

## Goals
- Run the **exact same C++ drawing code** (`epd.fb` 5,000-byte 1-bit framebuffer + `arabic_epd_assets.h`) on Linux/macOS/Windows and on ESP32-S3 so previews are pixel-identical to hardware.
- Hot-reload automatically in a local browser tab (`http://127.0.0.1:4154`) whenever C++ UI files change, displaying compiler errors cleanly in the UI if a build fails.
- Simulate real hardware interactions: `BOOT` tap/hold, `PWR` tap/hold (1.8s power-off Mushaf cover), `BOOT+PWR` Wi-Fi setup portal, Wi-Fi/SD/Battery/Audio state toggles, realistic full vs partial e-ink refresh feedback, optional browser audio playback, and 1-click PNG export.
- Zero external runtime dependencies: pure Python 3 stdlib server + `g++`/`clang++` native binary so anyone cloning the repo can run `./sim/run.sh` (or `python3 sim/server.py`) with no `npm install` or `pip install`.

## Non-Goals
- Full ESP32-S3 CPU, SPI bus, or ES8311 I2C register emulation (no QEMU/Wokwi).
- Simulating ODROID-GO in this first step (Waveshare e-paper first; can mirror the pattern for ODROID-GO later).
- Changing any existing ESP32 firmware behavior or increasing flash/RAM footprint.

## Constraints
- ESP32 firmware must still compile cleanly with PlatformIO (`pio run`) with zero behavior regressions.
- No PII, hardcoded `/home/...` paths, or Wi-Fi credentials inside `sim/`.

## Approaches Considered
1. **Approach A (Selected): Shared C++ UI Core + Hot-Reload Browser Simulator (`sim/`)**
   - Extracts pure 1-bit canvas drawing (`include/epd_canvas.h`) and UI rendering (`include/quran_ui.h`) shared by both ESP32 and a native `g++` runner, paired with a zero-dependency Python HTTP/SSE server and a sleek Waveshare enclosure web UI.
   - Tradeoff: Small refactor of `epd_1in54.h` / `main.cpp` to cleanly separate hardware I/O from framebuffer drawing.
2. **Approach B: Native C++ + SDL2 Desktop Window**
   - Lighter runtime, no browser needed, but keyboard-only controls without clickable enclosure buttons, state toggles, battery slider, or browser audio.
3. **Approach C: Full Chip Emulation (Wokwi / QEMU)**
   - Slow ~10-15s rebuild loop and missing Waveshare 1.54" LUT + ES8311 hardware models; defeats the fast-preview goal.

## Architecture & File Layout
- `include/epd_canvas.h`: Portable pure-C++ 200x200 1-bit framebuffer (`fb[5000]`) + all drawing primitives (`setPixel`, lines, rects, circles, octagons, bitmaps, numbers, 5x7 ASCII font).
- `include/epd_1in54.h`: Inherits from `EpdCanvas` and keeps only ESP32 SPI + LUT hardware methods.
- `include/quran_ui.h`: Shared pure-C++ UI state struct (`QuranUiState`) + `renderSurahCard()`, `renderPowerOffCover()`, and `renderPortalCard()`, called by both `src/main.cpp` (ESP32) and `sim/sim_runner.cpp` (PC).
- `sim/sim_runner.cpp`: Tiny native C++17 binary (`g++ -O2 -DEPD_SIMULATOR`) that reads commands/button events on stdin, runs the shared UI renderer, and emits JSON + base64 5,000-byte framebuffer + refresh mode (`full` / `partial`) on stdout.
- `sim/server.py`: Python 3 stdlib HTTP + SSE server (default port `4154`). Watches `include/` and `sim/sim_runner.cpp`, recompiles in ~0.3s on save, pushes live updates via `/events`, and proxies button/state actions to `sim_runner`.
- `sim/index.html`: Single-file dark studio UI featuring a realistic Waveshare 1.54" enclosure, crisp nearest-neighbor 200x200 e-ink canvas (with full-refresh flash effect), clickable press-and-hold `BOOT` and `PWR` hardware buttons, keyboard shortcuts, Surah picker, Wi-Fi/SD/Battery/Audio state controls, optional HTML5 Mishary Alafasy audio, live compile-error overlay, and 1-click PNG export.
- `sim/.build/` added to `.gitignore`.

## Verification Plan
- `pio run` succeeds cleanly for ESP32-S3 with no flash/RAM regressions.
- `python3 sim/server.py` compiles `sim_runner`, serves `http://127.0.0.1:4154`, renders Surah 1/67/114, handles `BOOT`/`PWR` taps & holds, hot-reloads on editing `include/quran_ui.h`, and displays clean errors on invalid C++.
