# Waveshare 1.54" E-Paper Local Simulator Implementation Plan

**Goal:** Build a zero-dependency local hot-reloading browser simulator in `waveshare-epaper-quran/sim/` that compiles and runs the exact same C++ 200x200 1-bit UI code flashed to the Waveshare ESP32-S3-ePaper-1.54.

**Architecture:** Extract pure framebuffer drawing (`include/epd_canvas.h`) and Mushaf UI rendering (`include/quran_ui.h`) from ESP32 SPI/I2S hardware code so both `src/main.cpp` (PlatformIO/ESP32) and `sim/sim_runner.cpp` (native `g++`) execute identical drawing code. Serve a Waveshare enclosure web UI (`sim/index.html`) from a Python 3 stdlib HTTP + SSE server (`sim/server.py`) that watches `include/` and `sim/` and recompiles in ~0.3s on save.

**Tech Stack:** C++17 (`g++` / PlatformIO `espressif32@6.9.0`), Python 3 stdlib (`http.server`, `subprocess`, `json`, `base64`), vanilla HTML5/Canvas/JS.

**Spec:** `docs/superpowers/specs/2026-12-07-epaper-simulator-design.md`

## Global Constraints
- Zero external runtime dependencies for the simulator (no `npm install`, no `pip install`).
- ESP32 firmware must compile cleanly with `pio run` with identical behavior and no flash/RAM bloat.
- No PII, hardcoded `/home/...` paths, Wi-Fi credentials, or em dashes.

## Review Focus
- `arabic_epd_assets.h` uses `<pgmspace.h>` and `PROGMEM`; ensure `#ifdef EPD_SIMULATOR` compatibility without breaking ESP32 builds.
- Invalid C++ edits must NOT crash `sim/server.py`; instead they broadcast the compiler stderr cleanly via SSE and recover automatically once fixed.
- Long-press timing (`BOOT` 0.55s, `PWR` 1.8s, `BOOT+PWR` 0.8s) and wake-from-power-off cover must match `src/main.cpp`.
- Both `full` and `partial` refresh flags must be forwarded to the browser canvas so e-ink flash feedback matches hardware.
- Browser audio playback must fail gracefully offline without breaking UI interactions.

---

### Task 1: Extract Portable `EpdCanvas` and `QuranUI` Headers
- Create `include/epd_canvas.h`: 200x200 1-bit `fb[5000]`, all drawing primitives, `FONT5X7`, `drawAscii`, `drawBmp`, `drawNumber`. Guard `pgmspace.h` / `PROGMEM` / `pgm_read_byte` cleanly when `EPD_SIMULATOR` is defined.
- Update `include/arabic_epd_assets.h` (and `scripts/generate_epd_assets.py`): guard `#include <pgmspace.h>` with `#ifdef EPD_SIMULATOR` shim (`#define PROGMEM`, `#define pgm_read_byte(addr) (*(const uint8_t*)(addr))`).
- Update `include/epd_1in54.h`: inherit from `EpdCanvas` and keep only ESP32 SPI/LUT hardware code.
- Create `include/quran_ui.h`: shared `AudioState` enum, `QuranUiState` struct, `renderSurahCard(EpdCanvas&, const QuranUiState&)`, `renderPowerOffCover(EpdCanvas&)`, `renderPortalCard(EpdCanvas&, const char*)`.
- Update `src/main.cpp` to call the shared `quran_ui.h` functions.
- Verify: `pio run` succeeds with exit code 0.

### Task 2: Native C++ Simulator Runner (`sim/sim_runner.cpp`)
- Create `sim/sim_runner.cpp`: links `include/epd_canvas.h`, `include/arabic_epd_assets.h`, `include/quran_ui.h`.
- Accepts line-based commands on stdin (`STATE`, `ACTION <name>`, `SET <key> <val>`, `QUIT`) and outputs one JSON line per frame containing `{surah, surahNum, ayahs, meccan, screen, audio, playingSurah, wifi, sd, battery, refresh, partialCount, fb_b64}`.
- Verify: compiles with `g++ -O2 -std=c++17 -DEPD_SIMULATOR -Iinclude sim/sim_runner.cpp -o sim/.build/epd_sim` in <1s and outputs valid 5,000-byte base64 frames for Idle, Playing, Paused, Power-Off Cover, and Wi-Fi Portal.

### Task 3: Zero-Dependency Hot-Reload Server (`sim/server.py`) & Browser UI (`sim/index.html`)
- Create `sim/server.py`: watches `include/*.h` and `sim/sim_runner.cpp`, recompiles into `sim/.build/epd_sim`, preserves UI state across hot reloads, serves `sim/index.html`, `/api/state`, `/api/action`, `/api/set`, `/api/surahs`, and `/events` (SSE).
- Create `sim/index.html`: dark studio layout with Waveshare 1.54" enclosure, crisp 200x200 1-bit canvas (with authentic full-refresh flash effect), clickable press-and-hold `BOOT` and `PWR` buttons (plus keyboard shortcuts), Surah picker, Wi-Fi/SD/Battery/Audio state controls, optional live Mishary Alafasy audio toggle, compiler error banner, and 1-click PNG export.
- Add `sim/run.sh` convenience launcher and update `.gitignore` (`sim/.build/`) + `README.md`.

### Task 4: End-to-End Verification
- Verify `pio run` (ESP32 firmware) succeeds.
- Verify `python3 sim/server.py` starts, renders live frames, handles button actions via HTTP API, hot-reloads when touching `include/quran_ui.h`, and cleanly surfaces & recovers from a simulated C++ compile error.
