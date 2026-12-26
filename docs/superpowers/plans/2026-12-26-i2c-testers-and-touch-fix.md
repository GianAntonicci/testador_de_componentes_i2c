# Touch FT6336 Fix & Expanded I2C Testers Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Fix and harden the FT6336U capacitive touch on the shared ESP32-S3 I2C bus (eliminating the BMP280 touch lockup), upgrade the I2C device catalog and paginated `TESTS` UI, and add 9 lightweight native-`Wire` functional testers (prioritizing `BMP280` and `PCF8574 LCD`).

**Architecture:** Keep the existing modular `I2CBus` -> `TestManager` -> `DeviceTester` -> `UiManager` architecture without adding third-party PlatformIO libraries. Eliminate repeated-start (`endTransmission(false)`) calls on the shared I2C bus, add automatic touch fault recovery and UI visibility, disambiguate shared I2C addresses via `DeviceKind`, and implement each new component/display tester as a small, non-blocking `DeviceTester` subclass over `Wire`.

**Tech Stack:** C++17 (Arduino framework on PlatformIO, `esp32-s3-devkitc-1`), `Wire`, `TFT_eSPI`, existing `Adafruit_SSD1306` and `Adafruit_BME280`.

**Spec:** [2026-12-26-i2c-testers-and-touch-fix-design.md](file:///home/antonicci/repositories/testador_i2c/docs/superpowers/specs/2026-12-26-i2c-testers-and-touch-fix-design.md)

## Global Constraints

- **Shared I2C Bus (`board_config.h`):** `SDA=16`, `SCL=15`, `I2C_CLOCK_HZ=100000`, `I2C_TIMEOUT_MS=50`. Onboard excluded addresses: `0x18` (ES8311), `0x38` (FT6336U).
- **No `Wire.begin()` inside testers:** Never call `Wire.begin()` or mutate clock/timeout outside `I2CBus::initWire()`.
- **No new `lib_deps`:** Keep `platformio.ini` dependencies unchanged.
- **Non-blocking `loop()`/`update()`:** All periodic sampling uses `millis()`; short hardware-mandated delays allowed only inside one-time `init()`.
- **Non-destructive EEPROM:** `Eeprom24cTester` must only use current-address sequential read (`Wire.requestFrom(addr, 4)` with zero address-write bytes).
- **Git Rules (`AGENTS.md`):** Never work on `main`; create a new branch per task (stacked from `dev` -> Task 1 -> Task 2 -> Task 3 -> Task 4); **1 commit per completed task** using Conventional Commits; zero `Co-authored-by:`; do not auto-merge or auto-push; run `pio run` before every commit.

## Review Focus

1. **Shared-bus touch drop while BMP280/external sensor is connected:** If `TouchFT6336::pollTap()` encounters 5 consecutive I2C errors, `available_` flips to `false` and `main.cpp` retries `touch.begin()` every 5s while surfacing `TOUCH OFF (err:N)` on both `HOME` and `DIAGNOSTICO` without requiring touch input.
2. **Address collision between `SHT3x` and `INA219` at `0x44`/`0x45`, and between `MPU6050` and `DS3231` at `0x68`:** `I2CBus::identifyDevice()` assigns a single `DeviceKind` per address; testers match only their own `DeviceKind`, so two testers never simultaneously initialize the same chip.
3. **8-bit vs 16-bit EEPROM data safety (`0x50`–`0x57`):** `Eeprom24cTester` never sends address bytes with STOP, preventing accidental writes to `AT24C01–16` while still verifying `AT24C32–512` (including the AT24C32 on DS3231 boards at `0x57`).
4. **Pagination bounds when devices disconnect on page > 0:** `UiManager::drawTests()` clamps `testsPage_` whenever `cardCount` shrinks so the screen never renders an empty page or out-of-bounds slice.
5. **Non-blocking multi-step conversions (`ADS1115`, `SHT3x`):** Triggering a conversion returns immediately and reads the result on a subsequent `update()` call once conversion time (>=15–20ms) has elapsed, never stalling touch polling.

---

### Task 1: Touch FT6336 & Shared I2C Bus Hardening

**Branch:** `fix/touch-shared-i2c-bus` (branched from `dev`)

**Files:**
- Modify: `include/touch_ft6336.h`
- Modify: `src/touch_ft6336.cpp`
- Modify: `include/i2c_bus.h`
- Modify: `src/i2c_bus.cpp`
- Modify: `include/ui_manager.h`
- Modify: `src/ui_manager.cpp`
- Modify: `src/main.cpp`

**Interfaces:**
- Produces:
  - `struct TouchStatus { bool available = false; uint32_t errorCount = 0; };` in `include/touch_ft6336.h`
  - `uint32_t TouchFT6336::errorCount() const;`
  - `TouchStatus TouchFT6336::status() const;`
  - `bool I2CBus::readRegs(uint8_t addr, uint8_t reg, uint8_t* buf, size_t len);`
  - `void UiManager::renderIfNeeded(const I2CScanResult& scan, const LogBuffer& log, const TestCardInfo* cards, size_t cardCount, const TouchStatus& touchStatus);`

- [ ] **Step 1: Create branch `fix/touch-shared-i2c-bus` from `dev`**

Run: `git checkout -b fix/touch-shared-i2c-bus dev`
Expected: Switched to new branch `fix/touch-shared-i2c-bus`.

- [ ] **Step 2: Harden `TouchFT6336` in `include/touch_ft6336.h` and `src/touch_ft6336.cpp`**
  - Add `TouchStatus` struct (`bool available`, `uint32_t errorCount`), `errorCount()`, and `status()`.
  - Add `static constexpr uint8_t MAX_CONSECUTIVE_ERRORS = 5;`, `uint8_t consecutiveErrors_ = 0;`, `uint32_t totalErrors_ = 0;`.
  - In `begin()`: reset `consecutiveErrors_ = 0` (preserve `totalErrors_` across recoveries so diagnostics show historical faults).
  - In `pollTap()`: replace `Wire.endTransmission(false)` with `Wire.endTransmission(true)`. On I2C failure (`endTransmission != 0` or `received != NUM_TOUCH_REGS`), increment `consecutiveErrors_` and `totalErrors_`; if `consecutiveErrors_ >= MAX_CONSECUTIVE_ERRORS`, set `available_ = false`. On successful read, reset `consecutiveErrors_ = 0`.

- [ ] **Step 3: Switch `I2CBus::readReg()` to STOP+START and add `readRegs()` in `include/i2c_bus.h` and `src/i2c_bus.cpp`**
  - Add `bool readRegs(uint8_t addr, uint8_t reg, uint8_t* buf, size_t len);` using `Wire.endTransmission(true)` followed by `Wire.requestFrom(addr, static_cast<uint8_t>(len))`.
  - Implement `readReg()` via `readRegs(addr, reg, &outVal, 1)`.

- [ ] **Step 4: Surface `TouchStatus` in `include/ui_manager.h`, `src/ui_manager.cpp`, and `src/main.cpp`**
  - Update `UiManager::renderIfNeeded(...)`, `drawHome(...)`, and `drawDiagnostic(...)` to accept `const TouchStatus& touchStatus` and include `touchStatus.available` + `touchStatus.errorCount` in dirty tracking (`lastTouchAvailable_`, `lastTouchErrors_`).
  - On `HOME`: when `!touchStatus.available`, render `DIAGNOSTICO` tile subtitle as `"TOUCH OFF (err:%lu)"` in `COL_ERR` instead of `SDA/SCL`.
  - On `DIAGNOSTICO`: show `Touch: OK` (green) or `Touch: OFF (err: %lu)` (red) in the diagnostic panel (adjust vertical spacing from `step = 24` to `step = 21` so all 7 lines fit cleanly inside `panelH = 156`).
  - In `src/main.cpp`: replace `touchRecoveryAttempted` boolean with `TOUCH_RECOVERY_INTERVAL_MS = 5000` and `lastTouchRecoveryMs` cooldown; invoke `tryRecoverTouch(now, scan)` periodically in `loop()` whenever `!touch.isAvailable()` and `!isBusShorted(scan.health)`. Pass `touch.status()` to `uiManager.renderIfNeeded(...)`.

- [ ] **Step 5: Verify build**

Run: `pio run`
Expected: `SUCCESS` with zero compilation errors.

- [ ] **Step 6: Commit Task 1**

```bash
git add include/touch_ft6336.h src/touch_ft6336.cpp include/i2c_bus.h src/i2c_bus.cpp include/ui_manager.h src/ui_manager.cpp src/main.cpp
git commit -m "fix: harden FT6336 shared I2C bus handling and add touch recovery diagnostics"
```

---

### Task 2: I2C Device Catalog Disambiguation, TestManager Scaling & Paginated `TESTS` UI

**Branch:** `feat/i2c-catalog-and-tests-ui` (branched from `fix/touch-shared-i2c-bus`)

**Files:**
- Modify: `include/i2c_bus.h`
- Modify: `src/i2c_bus.cpp`
- Modify: `include/test_manager.h`
- Modify: `src/test_manager.cpp`
- Modify: `src/testers/ssd1306_tester.cpp`
- Modify: `src/testers/bme280_tester.cpp`
- Modify: `include/ui_manager.h`
- Modify: `src/ui_manager.cpp`
- Modify: `src/main.cpp`

**Interfaces:**
- Consumes: `I2CBus::readRegs()` and `TouchStatus` from Task 1.
- Produces:
  - `enum class DeviceKind : uint8_t { UNKNOWN, ONBOARD, SSD1306, BMP280, BME280, PCF8574_LCD, MPU6050, MPU6500, MPU9250, DS3231, ADS1115, BH1750, INA219, SHT3X, EEPROM_24C };`
  - `I2CDeviceInfo::kind` field
  - `TestManager::MAX_TESTERS = 16`
  - `TestManager::collectCards(...)` returning only active/ready cards
  - `UiAction::TESTS_PREV`, `UiAction::TESTS_NEXT`, `UiManager::changeTestsPage(int8_t delta, size_t totalCards)`

- [ ] **Step 1: Create branch `feat/i2c-catalog-and-tests-ui` from `fix/touch-shared-i2c-bus`**

Run: `git checkout -b feat/i2c-catalog-and-tests-ui`
Expected: Switched to new branch `feat/i2c-catalog-and-tests-ui`.

- [ ] **Step 2: Add `DeviceKind` and full disambiguation in `include/i2c_bus.h` and `src/i2c_bus.cpp`**
  - Add `DeviceKind` enum and `DeviceKind kind = DeviceKind::UNKNOWN;` to `I2CDeviceInfo`.
  - Add internal helpers in `src/i2c_bus.cpp`:
    - `crc8Sht3x(const uint8_t* data, size_t len)` (polynomial `0x31`, init `0xFF`).
    - `probeSht3x(uint8_t addr)`: writes `0xF3, 0x2D` with `endTransmission(true)`, requests 3 bytes, checks `crc8Sht3x(buf, 2) == buf[2]`.
    - `probeIna219(uint8_t addr)`: calls `readRegs(addr, 0x00, buf, 2)` and checks `buf[0] != 0xFF || buf[1] != 0xFF`.
    - `probeDs3231(uint8_t addr)`: calls `readRegs(addr, 0x00, buf, 3)` and validates BCD digits (`(buf[0] & 0x0F) <= 9`, `((buf[0] >> 4) & 0x07) <= 5`, `(buf[1] & 0x0F) <= 9`, `((buf[1] >> 4) & 0x07) <= 5`).
  - Update `identifyDevice()` for all addresses in Spec Section 5.2, setting both `info.kind` and `info.name`.

- [ ] **Step 3: Scale `TestManager` and migrate existing testers to `DeviceKind`**
  - In `include/test_manager.h`: increase `MAX_TESTERS` to `16`.
  - In `src/test_manager.cpp`: update `collectCards()` to emit **only** slots where `slot.tester->isReady()` is `true`.
  - In `src/testers/ssd1306_tester.cpp` and `src/testers/bme280_tester.cpp`: update `detect()` to match `dev.kind == DeviceKind::SSD1306` / `dev.kind == DeviceKind::BME280` (still preferring primary address over secondary).

- [ ] **Step 4: Add active-only `TESTS` pagination and updated `HOME` subtitle in `ui_manager.{h,cpp}` and `src/main.cpp`**
  - Add `UiAction::TESTS_PREV`, `UiAction::TESTS_NEXT`, `size_t testsPage_ = 0;`, and `void changeTestsPage(int8_t delta, size_t totalCards);` (clamping `testsPage_` cleanly when `cardCount` shrinks).
  - In `drawTests()`:
    - Empty state (`cardCount == 0`): `"Nenhum modulo testavel ativo"` + `"BMP/BME, LCD, OLED, MPU, etc."`.
    - Clamp `testsPage_` to `(cardCount - 1) / MAX_CARDS`.
    - Render up to 3 cards starting at `testsPage_ * MAX_CARDS`.
    - Bottom buttons: if `cardCount <= 3`, full-width `TESTAR` (`10, 198, 300, 36`); if `cardCount > 3`, draw `< ANT` (`8, 198, 86, 36`), `TESTAR` (`102, 198, 116, 36`), `PROX >` (`226, 198, 86, 36`), and rebuild buttons whenever the pagination state (`cardCount > 3`) changes.
  - In `drawHome()`: set `TESTES` subtitle to `"%u ativo(s)"` when `cardCount > 0`, else `"Nenhum ativo"`.
  - In `src/main.cpp`: handle `UiAction::TESTS_PREV` and `UiAction::TESTS_NEXT` via `uiManager.changeTestsPage(...)`.

- [ ] **Step 5: Verify build**

Run: `pio run`
Expected: `SUCCESS` with zero compilation errors.

- [ ] **Step 6: Commit Task 2**

```bash
git add include/i2c_bus.h src/i2c_bus.cpp include/test_manager.h src/test_manager.cpp src/testers/ssd1306_tester.cpp src/testers/bme280_tester.cpp include/ui_manager.h src/ui_manager.cpp src/main.cpp
git commit -m "feat: add I2C device catalog disambiguation and paginated active tests UI"
```

---

### Task 3: Priority Functional Testers — BMP280 & PCF8574 I2C LCD

**Branch:** `feat/bmp280-lcd-testers` (branched from `feat/i2c-catalog-and-tests-ui`)

**Files:**
- Create: `include/testers/bmp280_tester.h`
- Create: `src/testers/bmp280_tester.cpp`
- Create: `include/testers/lcd_pcf8574_tester.h`
- Create: `src/testers/lcd_pcf8574_tester.cpp`
- Modify: `src/main.cpp`

**Interfaces:**
- Consumes: `DeviceTester`, `DeviceKind::BMP280`, `DeviceKind::PCF8574_LCD`.
- Produces: `BMP280Tester`, `LcdPcf8574Tester` registered in `main.cpp`.

- [ ] **Step 1: Create branch `feat/bmp280-lcd-testers`**

Run: `git checkout -b feat/bmp280-lcd-testers`
Expected: Switched to new branch `feat/bmp280-lcd-testers`.

- [ ] **Step 2: Implement `BMP280Tester` in `include/testers/bmp280_tester.h` and `src/testers/bmp280_tester.cpp`**
  - Detect `dev.kind == DeviceKind::BMP280` (prefer `0x76` over `0x77`).
  - `init()`: verify chip ID `0x58` at reg `0xD0` (using STOP+START), read 24 calibration bytes (`0x88`–`0x9F`) into `dig_T1..T3`, `dig_P1..P9`, write `0xF4 = 0x27` (normal mode, 1x oversampling) and `0xF5 = 0xA0` (standby 1000ms), take initial reading of `0xF7`–`0xFC` (6 bytes), apply Bosch datasheet floating-point compensation to produce `tempC_` and `pressureHpa_`.
  - `update()`: every `1500 ms`, ping + read temp & pressure, log on delta (`>= 0.5C` or `>= 1.0 hPa`).
  - `manualTest()`: immediate sample + log `BMP280: %.1fC %.1fhPa`.
  - `formatSummary()`: `Temp: %.1fC  Pres: %.1fhPa`.

- [ ] **Step 3: Implement `LcdPcf8574Tester` in `include/testers/lcd_pcf8574_tester.h` and `src/testers/lcd_pcf8574_tester.cpp`**
  - Detect `dev.kind == DeviceKind::PCF8574_LCD` (prefer `0x27` over `0x3F`).
  - Standard PCF8574 backpack pinout: `P0=RS (0x01)`, `P1=RW (0x02)`, `P2=EN (0x04)`, `P3=BL (0x08)`, `P4..P7=D4..D7`.
  - `init()`: ping address, run HD44780 4-bit init sequence (`0x30` x3, `0x20`, function set `0x28`, display on `0x0C`, entry mode `0x06`, clear `0x01`), render `"CYD I2C TESTER"` on line 1 (`0x80`) and `"LCD OK 0x%02X"` on line 2 (`0xC0`) with backlight ON.
  - `update()`: every `2000 ms`, ping address to verify connection.
  - `manualTest()`: increment `testCount_`, toggle `backlightOn_`, refresh LCD line 2 (`"0x%02X TESTE #%lu"`), log result.
  - `formatSummary()`: `"LCD 16x2/20x4 ativo"` or `"LCD OK | #%lu BL:%s"`.

- [ ] **Step 4: Register `BMP280Tester` and `LcdPcf8574Tester` in `src/main.cpp`**
  - Include both headers, instantiate `bmp280Tester` and `lcdPcf8574Tester`, register in `setup()`.

- [ ] **Step 5: Verify build**

Run: `pio run`
Expected: `SUCCESS` with zero compilation errors.

- [ ] **Step 6: Commit Task 3**

```bash
git add include/testers/bmp280_tester.h src/testers/bmp280_tester.cpp include/testers/lcd_pcf8574_tester.h src/testers/lcd_pcf8574_tester.cpp src/main.cpp
git commit -m "feat: add native Wire functional testers for BMP280 and PCF8574 I2C LCD"
```

---

### Task 4: Additional I2C Sensor & Peripheral Testers

**Branch:** `feat/i2c-sensor-testers` (branched from `feat/bmp280-lcd-testers`)

**Files:**
- Create: `include/testers/mpu6050_tester.h`, `src/testers/mpu6050_tester.cpp`
- Create: `include/testers/ds3231_tester.h`, `src/testers/ds3231_tester.cpp`
- Create: `include/testers/ads1115_tester.h`, `src/testers/ads1115_tester.cpp`
- Create: `include/testers/bh1750_tester.h`, `src/testers/bh1750_tester.cpp`
- Create: `include/testers/ina219_tester.h`, `src/testers/ina219_tester.cpp`
- Create: `include/testers/sht3x_tester.h`, `src/testers/sht3x_tester.cpp`
- Create: `include/testers/eeprom24c_tester.h`, `src/testers/eeprom24c_tester.cpp`
- Modify: `src/main.cpp`

**Interfaces:**
- Consumes: `DeviceTester`, `DeviceKind` values from Task 2.
- Produces: 7 additional `DeviceTester` implementations registered in `main.cpp` (11 total).

- [ ] **Step 1: Create branch `feat/i2c-sensor-testers`**

Run: `git checkout -b feat/i2c-sensor-testers`
Expected: Switched to new branch `feat/i2c-sensor-testers`.

- [ ] **Step 2: Implement `Mpu6050Tester` and `Ds3231Tester`**
  - `Mpu6050Tester`: matches `MPU6050`/`MPU6500`/`MPU9250`; writes `PWR_MGMT_1` (`0x6B`) = `0x00`; reads 8 bytes from `0x3B` (`ax, ay, az` / `16384.0f` in g, `temp` = `raw / 340.0f + 36.53f`) every `1000 ms`; summary `A:%.2f,%.2f,%.2fg %.1fC`.
  - `Ds3231Tester`: matches `DS3231`; reads `0x00`–`0x06` (BCD decode `hh:mm:ss` and `dd/mm/yy`) + `0x11`–`0x12` (temp = `msb + (lsb >> 6) * 0.25f`) every `1000 ms`; summary `%02u:%02u:%02u  Temp:%.1fC`.

- [ ] **Step 3: Implement `Ads1115Tester`, `Bh1750Tester`, and `Ina219Tester`**
  - `Ads1115Tester`: matches `ADS1115`; non-blocking state machine (`IDLE` -> write config reg `0x01` single-shot ±4.096V 128 SPS -> wait `>= 15 ms` -> read conversion reg `0x00`, `volts = raw * 4.096f / 32768.0f`) cycling AIN0 and AIN1 every `1500 ms`; `manualTest()` reads AIN0–AIN3 and logs all 4; summary `A0:%.2fV  A1:%.2fV`.
  - `Bh1750Tester`: matches `BH1750`; `init()` writes `0x01` (Power On) + `0x10` (Continuous H-Res); reads 2 bytes (`lux = raw / 1.2f`) every `1500 ms`; summary `Luz: %.1f lux`.
  - `Ina219Tester`: matches `INA219`; `init()` writes config `0x00 = 0x399F`; reads bus voltage reg `0x02` (`((raw >> 3) * 4) / 1000.0f` V) and shunt voltage reg `0x01` (`raw * 0.01f` mV -> `/ 0.1f` = `raw * 0.1f` mA assuming 0.1Ω shunt) every `1500 ms`; summary `Bus:%.2fV  I:%.1fmA`.

- [ ] **Step 4: Implement `Sht3xTester` and `Eeprom24cTester`**
  - `Sht3xTester`: matches `SHT3X`; non-blocking state machine (send `0x24, 0x00` -> wait `>= 20 ms` -> read 6 bytes + verify CRC-8 poly `0x31` init `0xFF`) every `2000 ms`; `temp = -45.0f + 175.0f * rawT / 65535.0f`, `hum = 100.0f * rawH / 65535.0f`; summary `Temp:%.1fC  Umid:%.1f%%`.
  - `Eeprom24cTester`: matches `EEPROM_24C`; pure current-address sequential read (`Wire.requestFrom(addr, 4)` — zero address write bytes, 100% non-destructive on both 8-bit and 16-bit EEPROMs) on `init()` and `manualTest()`; ping every `2000 ms`; summary `Read: %02X %02X %02X %02X`.

- [ ] **Step 5: Register all 7 testers in `src/main.cpp`**
  - Include all 7 headers, instantiate static testers, register in `setup()` (total 11 testers <= `TestManager::MAX_TESTERS = 16`).

- [ ] **Step 6: Verify build & memory footprint**

Run: `pio run`
Expected: `SUCCESS` with zero compilation errors and healthy RAM/Flash percentages.

- [ ] **Step 7: Commit Task 4**

```bash
git add include/testers/*.h src/testers/*.cpp src/main.cpp
git commit -m "feat: add functional I2C testers for MPU6050, DS3231, ADS1115, BH1750, INA219, SHT3x, and AT24Cxx"
```
