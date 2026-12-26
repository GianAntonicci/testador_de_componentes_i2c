# CYD ESP32-S3 I2C Component Tester Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build a modular, multi-screen benchtop I2C component tester firmware for the black ESP32-S3 CYD (ES3C28P, 2.8" 320×240 ILI9341 + FT6336 capacitive touch) across 6 sequential Git tasks.

**Architecture:** Six cleanly separated C++ modules (`board_config`, `i2c_bus`, `log_buffer`, `ui_manager`, `test_manager` + `testers/*`, `touch_ft6336`) orchestrated by a non-blocking `millis()` loop in `src/main.cpp`. Shared I2C bus (`SDA=IO16`, `SCL=IO15`) serves both external modules and onboard `FT6336` touch (`0x38`), with onboard addresses tagged `[INT]` so they never pollute external device counts or functional tests.

**Tech Stack:** PlatformIO, Arduino ESP32 (`esp32-s3-devkitc-1`), `Wire`, `TFT_eSPI`, `Adafruit_SSD1306`, `Adafruit_GFX`, `Adafruit_BME280`, `Adafruit_Unified_Sensor`, custom lightweight `FT6336` I2C touch driver.

**Spec:** [2026-12-25-cyd-i2c-tester-design.md](file:///home/antonicci/repositories/testador_i2c/docs/superpowers/specs/2026-12-25-cyd-i2c-tester-design.md)

## Global Constraints
- MCU/Board: `esp32-s3-devkitc-1`, `platform = espressif32`, `framework = arduino`, `monitor_speed = 115200`, `-DARDUINO_USB_MODE=1`, `-DARDUINO_USB_CDC_ON_BOOT=1`.
- Display: `ILI9341_2_DRIVER`, 320×240 landscape (`setRotation(1)`), `MOSI=11`, `SCLK=12`, `MISO=13`, `CS=10`, `DC=46`, `RST=-1`, `BL=45`.
- Shared I2C: `I2C_SDA=16`, `I2C_SCL=15`, `I2C_FREQ=100000`, `I2C_TIMEOUT_MS=50`.
- Touch: Capacitive `FT6336U` at `0x38`, `TOUCH_INT=17`, `TOUCH_RST=18` (remove unused `XPT2046_Touchscreen`).
- Non-blocking `loop()`: no long `delay()` calls; use `millis()` timers.
- Git rules (`AGENTS.md`): never commit on `main`; 1 new branch per task chained from `dev`; exactly 1 Conventional Commit per task; zero `Co-authored-by:` or AI attribution; run `pio run` before every commit; never merge to `dev` or push without explicit user request.

## Review Focus
1. **Bus shorted to GND on boot (`SDA=LOW` or `SCL=LOW`):** `I2CBus::checkLines()` detects fault, reports `BusStatus::SHORT_SDA` / `SHORT_SCL` / `SHORT_BOTH`, skips scan cleanly without hanging, and allows recovery via `RE-CHECK`.
2. **Onboard I2C devices (`0x38` FT6336, `0x18` ES8311):** `I2CBus::scan()` marks them `isOnboard=true`, excludes them from `externalCount`, and `TestManager` never triggers bench testers on onboard addresses.
3. **BMP280 (`0x58`) vs BME280 (`0x60`) at `0x76`/`0x77`:** `I2CBus` reads register `0xD0` to label them accurately; `BME280Tester::detect()` only matches when `chipId == 0x60`.
4. **Transient I2C glitch vs real disconnect:** `TestManager` keeps `ready=true` across 1–2 consecutive failures and only calls `reset()` on the 3rd consecutive failure (`kDisconnectThreshold = 3`).
5. **Touch bounce & coordinate bounds:** `TouchFT6336` debounces presses (`>= 220ms`), clamps mapped coordinates to `[0..319, 0..239]`, and ignores release/noise frames.

---

### Task 1: Setup do Projeto PlatformIO (`feat/setup-platformio`)

**Files:**
- Modify: `platformio.ini`
- Create: `include/board_config.h`
- Modify: `src/main.cpp`
- Include in commit: `docs/superpowers/specs/2026-12-25-cyd-i2c-tester-design.md`, `docs/superpowers/plans/2026-12-25-cyd-i2c-tester.md`

**Interfaces:**
- Consumes: none
- Produces (`include/board_config.h`):
  - `constexpr uint8_t PIN_I2C_SDA = 16;`, `PIN_I2C_SCL = 15;`
  - `constexpr uint32_t I2C_CLOCK_HZ = 100000;`, `constexpr uint16_t I2C_TIMEOUT_MS = 50;`
  - `constexpr uint8_t PIN_TFT_BL = 45;`, `constexpr uint16_t SCREEN_WIDTH = 320;`, `SCREEN_HEIGHT = 240;`
  - `constexpr uint8_t PIN_TOUCH_INT = 17;`, `PIN_TOUCH_RST = 18;`, `TOUCH_I2C_ADDR = 0x38;`
  - `constexpr bool TOUCH_SWAP_XY = true;`, `TOUCH_INVERT_X = false;`, `TOUCH_INVERT_Y = true;` (tweakable for `setRotation(1)`)
  - `constexpr uint8_t ONBOARD_I2C_ADDRS[] = {0x18, 0x38};`

- [ ] **Step 1: Create branch `feat/setup-platformio` from `dev`**
  Run: `git checkout -b feat/setup-platformio`

- [ ] **Step 2: Configure `platformio.ini` for ESP32-S3 ES3C28P**
  Set `[env:esp32-s3-devkitc-1]`, `platform = espressif32`, `board = esp32-s3-devkitc-1`, `framework = arduino`, `monitor_speed = 115200`.
  Add `build_flags` for `ARDUINO_USB_MODE=1`, `ARDUINO_USB_CDC_ON_BOOT=1`, `USER_SETUP_LOADED=1`, `ILI9341_2_DRIVER=1`, `TFT_WIDTH=240`, `TFT_HEIGHT=320`, `TFT_MOSI=11`, `TFT_SCLK=12`, `TFT_MISO=13`, `TFT_CS=10`, `TFT_DC=46`, `TFT_RST=-1`, `TFT_BL=45`, `TFT_BACKLIGHT_ON=HIGH`, `LOAD_GLCD=1`, `LOAD_FONT2=1`, `LOAD_FONT4=1`, `SPI_FREQUENCY=40000000`, `SPI_READ_FREQUENCY=20000000`.
  Set `lib_deps`: `bodmer/TFT_eSPI@^2.5.43`, `adafruit/Adafruit GFX Library@^1.11.9`, `adafruit/Adafruit SSD1306@^2.5.10`, `adafruit/Adafruit BME280 Library@^2.2.4`, `adafruit/Adafruit Unified Sensor@^1.1.14`.

- [ ] **Step 3: Create `include/board_config.h` and minimal `src/main.cpp`**
  Define all pin/bus/screen/touch constants in `include/board_config.h`.
  Implement minimal `setup()` (init `Serial`, backlight pin `PIN_TFT_BL`) and non-blocking `loop()` in `src/main.cpp`.

- [ ] **Step 4: Verify compilation**
  Run: `pio run`
  Expected: `SUCCESS` building firmware for `esp32-s3-devkitc-1`.

- [ ] **Step 5: Commit Task 1**
  ```bash
  git add platformio.ini include/board_config.h src/main.cpp docs/superpowers/
  git commit -m "build: configure PlatformIO for ESP32-S3 CYD and board pinout"
  ```

---

### Task 2: Módulo de Diagnóstico e Scanner I2C (`feat/i2c-scanner`)

**Files:**
- Create: `include/i2c_bus.h`
- Create: `src/i2c_bus.cpp`
- Modify: `src/main.cpp`

**Interfaces:**
- Consumes: `include/board_config.h`
- Produces (`include/i2c_bus.h`):
  - `enum class BusHealth : uint8_t { OK, NO_DEVICES, SHORT_SDA, SHORT_SCL, SHORT_BOTH, BUS_ERROR };`
  - `struct I2CDeviceInfo { uint8_t address; uint8_t chipId; bool hasChipId; bool isOnboard; char name[24]; };`
  - `struct I2CScanResult { BusHealth health; bool sdaHigh; bool sclHigh; uint8_t totalCount; uint8_t externalCount; uint32_t errorCount; uint32_t scanCount; I2CDeviceInfo devices[16]; };`
  - `class I2CBus`:
    - `BusHealth begin();` (checks lines with `INPUT_PULLUP`, then initializes `Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL)`, `setClock`, `setTimeOut`)
    - `BusHealth recheckLines();` (temporarily ends `Wire`, checks lines, re-initializes `Wire` so touch keeps working)
    - `const I2CScanResult& scan();` (scans `0x01..0x7F`, skips if shorted, identifies devices & `WHO_AM_I`, counts `errorCount` on `err == 4`)
    - `bool readReg(uint8_t addr, uint8_t reg, uint8_t& outVal);`
    - `bool ping(uint8_t addr, uint8_t* outErr = nullptr);`
    - `const I2CScanResult& lastResult() const;`
    - `const I2CDeviceInfo* findExternal(uint8_t addr) const;`
    - `static bool isOnboardAddr(uint8_t addr);`
    - `static const char* healthToString(BusHealth h);`

- [ ] **Step 1: Create branch `feat/i2c-scanner`**
  Run: `git checkout -b feat/i2c-scanner`

- [ ] **Step 2: Create `include/i2c_bus.h` and `src/i2c_bus.cpp`**
  Implement `I2CBus` with:
  - Electrical check (`INPUT_PULLUP` on `SDA`/`SCL`) returning `SHORT_SDA`, `SHORT_SCL`, `SHORT_BOTH`, or `OK`.
  - Address name mapping: `0x3C`/`0x3D` SSD1306, `0x76`/`0x77` BMP280/BME280 (disambiguated via `readReg(addr, 0xD0)`: `0x60` -> `BME280`, `0x58` -> `BMP280`), `0x68` MPU6050/DS3231 (`readReg(addr, 0x75)`: `0x68`/`0x70`/`0x71` -> `MPU6050/MPU9250`, else `DS3231/RTC`), `0x27`/`0x3F` PCF8574/LCD, `0x48` ADS1115, `0x38` FT6336 Touch (`[INT]`), `0x18` ES8311 Audio (`[INT]`).
  - `externalCount` excludes `isOnboard` devices; `health` is `NO_DEVICES` when `externalCount == 0` and no bus fault/error.

- [ ] **Step 3: Wire boot check + periodic scan into `src/main.cpp`**
  Run `i2cBus.begin()` and initial `i2cBus.scan()` in `setup()`, printing formatted scan results to `Serial`. Add non-blocking `millis()` periodic scan (every 2000ms) in `loop()`.

- [ ] **Step 4: Verify compilation**
  Run: `pio run`
  Expected: `SUCCESS` with zero errors/warnings in `i2c_bus.cpp`.

- [ ] **Step 5: Commit Task 2**
  ```bash
  git add include/i2c_bus.h src/i2c_bus.cpp src/main.cpp
  git commit -m "feat: add I2C bus diagnostics and device scanner with Chip ID detection"
  ```

---

### Task 3: Log Circular e Interface Multi-Tela (`feat/ui-serial-log`)

**Files:**
- Create: `include/log_buffer.h`
- Create: `src/log_buffer.cpp`
- Create: `include/ui_manager.h`
- Create: `src/ui_manager.cpp`
- Modify: `src/main.cpp`

**Interfaces:**
- Consumes: `include/board_config.h`, `include/i2c_bus.h`
- Produces:
  - `include/log_buffer.h`:
    - `enum class LogLevel : uint8_t { INFO, OK, WARN, ERR };`
    - `struct LogEntry { uint32_t timestampMs; LogLevel level; char text[52]; };`
    - `class LogBuffer`:
      - `void add(LogLevel level, const char* fmt, ...);` (stores in 48-entry circular buffer AND mirrors to `Serial.println`)
      - `void clear();`
      - `size_t count() const;`
      - `bool getFromNewest(size_t indexFromNewest, LogEntry& out) const;`
      - `uint32_t revision() const;`
  - `include/ui_manager.h`:
    - `enum class ScreenId : uint8_t { HOME, SCANNER, TESTS, LOG, DIAGNOSTIC };`
    - `enum class UiAction : uint8_t { NONE, NAV_HOME, NAV_SCANNER, NAV_TESTS, NAV_LOG, NAV_DIAGNOSTIC, RESCAN, MANUAL_TEST, LOG_UP, LOG_DOWN, LOG_CLEAR, RECHECK_BUS };`
    - `struct TestCardInfo { char title[24]; char detail[36]; bool ready; };`
    - `struct TouchButton { int16_t x, y, w, h; UiAction action; };`
    - `class UiManager`:
      - `void begin();` (initializes `TFT_eSPI`, `setRotation(1)`, backlight `HIGH`, draws `HOME`)
      - `void setScreen(ScreenId screen);`
      - `ScreenId currentScreen() const;`
      - `void markDirty();`
      - `void renderIfNeeded(const I2CScanResult& scan, const LogBuffer& log, const TestCardInfo* cards, size_t cardCount);`
      - `UiAction hitTest(int16_t x, int16_t y) const;`
      - `void scrollLog(int8_t delta, size_t totalEntries);`

- [ ] **Step 1: Create branch `feat/ui-serial-log`**
  Run: `git checkout -b feat/ui-serial-log`

- [ ] **Step 2: Create `include/log_buffer.h` and `src/log_buffer.cpp`**
  Implement 48-line ring buffer with `vsnprintf` formatting, `millis()` timestamp prefix `[MM:SS]`, `Serial` mirroring, `clear()`, `getFromNewest()`, and `revision()` counter for dirty-checking.

- [ ] **Step 3: Create `include/ui_manager.h` and `src/ui_manager.cpp`**
  Implement 320×240 landscape multi-screen UI (`TFT_eSPI`):
  - Fixed header (28px): status badge (`I2C OK` green, `SEM DISP.` amber, `CURTO` / `ERRO` red) + `< VOLTAR` button on sub-screens.
  - `HOME`: 2×2 grid of large touch buttons (`SCANNER I2C`, `TESTES`, `SERIAL LOG`, `DIAGNOSTICO`) with live summary subtitles.
  - `SCANNER`: scrollable/compact list of detected devices (`0x3C SSD1306`, `0x76 BME280 [60]`, `0x38 FT6336 [INT]`) + bottom `[ RE-SCAN ]`.
  - `TESTS`: renders `TestCardInfo` cards + bottom `[ TESTAR ]`.
  - `LOG`: 10-line terminal area with color-coded levels + bottom `[ SUBIR ]`, `[ DESCER ]`, `[ LIMPAR ]`.
  - `DIAGNOSTIC`: SDA/SCL levels, clock `100kHz`, timeout `50ms`, scan/error counters + bottom `[ RE-CHECK ]`.
  - Populate `buttons_` array per screen so `hitTest(x, y)` matches rendered buttons 1-to-1.

- [ ] **Step 4: Integrate `LogBuffer` and `UiManager` in `src/main.cpp`**
  Initialize UI and log boot/scan events to `LogBuffer`; render UI in `loop()` without blocking.

- [ ] **Step 5: Verify compilation**
  Run: `pio run`
  Expected: `SUCCESS`.

- [ ] **Step 6: Commit Task 3**
  ```bash
  git add include/log_buffer.h src/log_buffer.cpp include/ui_manager.h src/ui_manager.cpp src/main.cpp
  git commit -m "feat: add circular log buffer and multi-screen TFT UI"
  ```

---

### Task 4: Gerenciador de Testes Condicionais (`feat/test-manager`)

**Files:**
- Create: `include/device_tester.h`
- Create: `include/test_manager.h`
- Create: `src/test_manager.cpp`
- Modify: `src/main.cpp`

**Interfaces:**
- Consumes: `include/i2c_bus.h`, `include/log_buffer.h`, `include/ui_manager.h`
- Produces:
  - `include/device_tester.h`:
    - `class DeviceTester`:
      - `virtual const char* name() const = 0;`
      - `virtual bool detect(const I2CScanResult& scan, uint8_t& outAddr) const = 0;`
      - `virtual bool init(uint8_t addr, LogBuffer& log) = 0;`
      - `virtual bool update(uint32_t nowMs, LogBuffer& log) = 0;` (returns `true` if healthy, `false` on I2C failure)
      - `virtual bool manualTest(LogBuffer& log) = 0;`
      - `virtual void reset() = 0;`
      - `virtual bool isReady() const = 0;`
      - `virtual void formatSummary(char* buf, size_t len) const = 0;`
  - `include/test_manager.h`:
    - `class TestManager`:
      - `static constexpr uint8_t kDisconnectThreshold = 3;`
      - `bool registerTester(DeviceTester* tester);`
      - `void onScanResult(const I2CScanResult& scan, LogBuffer& log);` (lazy init when detected & not ready; increments `missCount` when absent and resets after `kDisconnectThreshold`)
      - `void update(uint32_t nowMs, LogBuffer& log);` (calls `update()` on ready testers; increments `missCount` on failure and resets after `kDisconnectThreshold`)
      - `uint8_t runManualTests(LogBuffer& log);`
      - `size_t collectCards(TestCardInfo* outCards, size_t maxCards) const;`
      - `uint8_t activeCount() const;`

- [ ] **Step 1: Create branch `feat/test-manager`**
  Run: `git checkout -b feat/test-manager`

- [ ] **Step 2: Create `include/device_tester.h`, `include/test_manager.h`, `src/test_manager.cpp`**
  Implement `TestManager` with fixed slot array (up to 8 registered `DeviceTester*`), per-slot `activeAddr`, `missCount`, lazy `init()`, disconnect debounce (`kDisconnectThreshold = 3`), `update()`, `runManualTests()`, and `collectCards()`.

- [ ] **Step 3: Wire `TestManager` into `src/main.cpp`**
  Pass scan results to `testManager.onScanResult(...)`, call `testManager.update(millis(), logBuffer)` in `loop()`, and feed `collectCards()` into `ui.renderIfNeeded(...)`.

- [ ] **Step 4: Verify compilation**
  Run: `pio run`
  Expected: `SUCCESS`.

- [ ] **Step 5: Commit Task 4**
  ```bash
  git add include/device_tester.h include/test_manager.h src/test_manager.cpp src/main.cpp
  git commit -m "feat: add conditional test manager with lazy init and disconnect debounce"
  ```

---

### Task 5: Testes Funcionais Iniciais — SSD1306 e BME280 (`feat/component-tests`)

**Files:**
- Create: `include/testers/ssd1306_tester.h`
- Create: `src/testers/ssd1306_tester.cpp`
- Create: `include/testers/bme280_tester.h`
- Create: `src/testers/bme280_tester.cpp`
- Modify: `src/main.cpp`

**Interfaces:**
- Consumes: `include/device_tester.h`, `include/i2c_bus.h`, `include/log_buffer.h`, `Adafruit_SSD1306`, `Adafruit_BME280`
- Produces:
  - `class SSD1306Tester : public DeviceTester`:
    - `detect()` matches external device at `0x3C` (or `0x3D` fallback).
    - `init()` initializes `Adafruit_SSD1306(128, 64, &Wire, -1)` at `addr` and renders confirmation screen (border + `"CYD I2C TESTER"` + `"SSD1306 OK"` + addr).
    - `update()` periodically pings `addr` (every 2000ms) via `Wire.beginTransmission`/`endTransmission` to verify presence.
    - `manualTest()` cycles/redraws a visual test pattern (inverted/normal + test counter) on the OLED and logs result.
  - `class BME280Tester : public DeviceTester`:
    - `detect()` matches external device at `0x76` or `0x77` ONLY when `hasChipId && chipId == 0x60` (ignores `BMP280` `0x58`).
    - `init()` initializes `Adafruit_BME280` via `bme_.begin(addr, &Wire)` and reads initial T/RH.
    - `update()` reads temperature (°C) and humidity (%) every 2000ms; returns `false` if `isnan(temp) || isnan(hum)` so `TestManager` debounce handles disconnects.
    - `manualTest()` forces immediate read, updates cached values, and logs `BME280: XX.XC XX.X%RH`.

- [ ] **Step 1: Create branch `feat/component-tests`**
  Run: `git checkout -b feat/component-tests`

- [ ] **Step 2: Implement `SSD1306Tester` (`include/testers/ssd1306_tester.h`, `src/testers/ssd1306_tester.cpp`)**
  Implement `detect`, `init`, `update`, `manualTest`, `reset`, `isReady`, `formatSummary`.

- [ ] **Step 3: Implement `BME280Tester` (`include/testers/bme280_tester.h`, `src/testers/bme280_tester.cpp`)**
  Implement `detect` (strictly `chipId == 0x60`), `init`, `update`, `manualTest`, `reset`, `isReady`, `formatSummary`.

- [ ] **Step 4: Register both testers in `src/main.cpp`**
  Instantiate `SSD1306Tester` and `BME280Tester` and register them with `testManager.registerTester(...)` before the first scan.

- [ ] **Step 5: Verify compilation**
  Run: `pio run`
  Expected: `SUCCESS`.

- [ ] **Step 6: Commit Task 5**
  ```bash
  git add include/testers/ src/testers/ src/main.cpp
  git commit -m "feat: add functional testers for SSD1306 OLED and BME280 sensor"
  ```

---

### Task 6: Controles Touch Capacitivo FT6336 (`feat/touch-controls`)

**Files:**
- Create: `include/touch_ft6336.h`
- Create: `src/touch_ft6336.cpp`
- Modify: `src/main.cpp`

**Interfaces:**
- Consumes: `include/board_config.h`, `include/ui_manager.h`, `Wire`
- Produces (`include/touch_ft6336.h`):
  - `struct TouchPoint { int16_t x; int16_t y; bool pressed; };`
  - `class TouchFT6336`:
    - `bool begin();` (pulses `PIN_TOUCH_RST` LOW->HIGH cleanly without blocking `loop`, configures `PIN_TOUCH_INT` as `INPUT_PULLUP`, pings `TOUCH_I2C_ADDR`)
    - `bool pollTap(uint32_t nowMs, TouchPoint& out);` (reads FT6336 regs `0x02..0x06`, maps raw 240×320 portrait coordinates to 320×240 landscape via `TOUCH_SWAP_XY`/`TOUCH_INVERT_X`/`TOUCH_INVERT_Y`, clamps to `[0..319, 0..239]`, enforces `>= 220ms` debounce and edge detection)
    - `bool isAvailable() const;`

- [ ] **Step 1: Create branch `feat/touch-controls`**
  Run: `git checkout -b feat/touch-controls`

- [ ] **Step 2: Create `include/touch_ft6336.h` and `src/touch_ft6336.cpp`**
  Implement lightweight I2C `FT6336` driver sharing `&Wire`, with clean edge-triggered + debounced `pollTap()`.

- [ ] **Step 3: Wire touch actions to `UiManager`, `I2CBus`, `LogBuffer`, and `TestManager` in `src/main.cpp`**
  In `loop()`, poll `touch.pollTap(now, pt)` every ~30ms; dispatch `ui.hitTest(pt.x, pt.y)` to:
  - `NAV_HOME` / `NAV_SCANNER` / `NAV_TESTS` / `NAV_LOG` / `NAV_DIAGNOSTIC` -> `ui.setScreen(...)`
  - `RESCAN` -> immediate `i2cBus.scan()` + `testManager.onScanResult(...)` + log
  - `MANUAL_TEST` -> `testManager.runManualTests(logBuffer)` + `ui.markDirty()`
  - `LOG_UP` / `LOG_DOWN` -> `ui.scrollLog(+3/-3, logBuffer.count())`
  - `LOG_CLEAR` -> `logBuffer.clear()` + `ui.markDirty()`
  - `RECHECK_BUS` -> `i2cBus.recheckLines()` + `i2cBus.scan()` + log + `ui.markDirty()`

- [ ] **Step 4: Verify compilation**
  Run: `pio run`
  Expected: `SUCCESS` for the complete firmware.

- [ ] **Step 5: Commit Task 6**
  ```bash
  git add include/touch_ft6336.h src/touch_ft6336.cpp src/main.cpp
  git commit -m "feat: add FT6336 capacitive touch driver and screen navigation controls"
  ```
