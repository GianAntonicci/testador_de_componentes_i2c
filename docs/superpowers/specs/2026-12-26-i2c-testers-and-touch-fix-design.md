# Design: Touch FT6336 Fix & Expanded I2C Component/Display Testers

**Date:** 2026-12-26
**Target Hardware:** CYD ESP32-S3 (`esp32-s3-devkitc-1`, ILI9341 320x240, FT6336U capacitive touch on shared I2C bus `SDA=16`, `SCL=15`)

---

## 1. Intent & Why

1. **Fix & harden FT6336U touch on the shared I2C bus:** When an external `BMP280` is connected to `CN1`, the scanner reports `I2C OK`, yet the onboard capacitive touch (`0x38`) stops responding. Because the touch controller shares `SDA=16` and `SCL=15` with external modules, any bus-protocol fragility (such as repeated start `endTransmission(false)`) or missing runtime recovery locks the user out of the UI.
2. **Expand functional I2C testers:** Today only `SSD1306` and `BME280` have functional testers, and the `TESTS` screen renders at most 3 static cards (including disconnected testers). The user wants a broader bench-tester prioritizing **BMP280** and **PCF8574 I2C LCD displays (16x2/20x4)**, plus a solid catalog of common I2C sensors and peripherals.

---

## 2. Goals, Non-Goals & Anti-Goals

### Goals
- Stabilize `TouchFT6336` and `I2CBus` on the shared ESP32-S3 I2C bus so external devices (especially `BMP280`) do not break touch input, with automatic runtime recovery and touch diagnostics visible on screen and Serial.
- Add **9 new lightweight native-`Wire` functional testers** (11 total with existing `SSD1306` and `BME280`), prioritizing `BMP280` and `PCF8574 LCD`:
  1. `BMP280` (`0x76`/`0x77`, Chip ID `0x58`) — temperature (°C) and pressure (hPa)
  2. `PCF8574 LCD` (`0x27`/`0x3F`) — HD44780 4-bit I2C backpack (16x2/20x4): display test message + backlight toggle on manual test
  3. `MPU6050 / MPU6500 / MPU9250` (`0x68`/`0x69`, `WHO_AM_I` `0x68`/`0x70`/`0x71`) — 3-axis acceleration (g) + internal temp (°C)
  4. `DS3231 RTC` (`0x68`, disambiguated from MPU) — time (`HH:MM:SS`) + internal temp (°C)
  5. `ADS1115` (`0x48`–`0x4B`) — 16-bit ADC voltage readings (AIN0 continuous, AIN0–AIN3 on manual test)
  6. `BH1750` (`0x23`/`0x5C`) — ambient light (lux)
  7. `INA219` (`0x40`/`0x41`/`0x44`/`0x45`, disambiguated from `SHT3x`) — bus voltage (V) and current (mA)
  8. `SHT3x` (`0x44`/`0x45`, validated with CRC-8) — temperature (°C) and humidity (%RH)
  9. `AT24Cxx EEPROM` (`0x50`–`0x57`) — non-destructive read verification (first 4 bytes hex preview)
- Disambiguate shared I2C addresses cleanly in `I2CBus` using a `DeviceKind` enum in `I2CDeviceInfo` so two testers never claim the same physical chip.
- Update `TestManager` (`MAX_TESTERS = 16`) and the `TESTS` screen to display **only connected/active testers**, with Prev/Next pagination when more than 3 are active simultaneously.

### Non-Goals
- Supporting devices at `0x38` (e.g., AHT10/AHT20), which physically collide with the onboard `FT6336U` touch controller (`0x38`).
- Destructive write tests on EEPROMs (must preserve user data).
- Adding new third-party libraries to `platformio.ini`.
- Hot-plug support (bench workflow remains power-off before swapping modules, per `AGENTS.md`).

### Anti-Goals
- Any tester calling `Wire.begin()` without pin arguments or mutating `I2C_CLOCK_HZ`/`I2C_TIMEOUT_MS` (breaks shared bus and touch).
- Blocking `delay()` calls inside `loop()` or `update()` (must remain `millis()`-driven; short hardware-mandated delays allowed only inside one-time `init()`, e.g., HD44780 4-bit startup sequence).
- Silent touch failure with no recovery or diagnostic visibility.

---

## 3. Constraints

- **Hardware:** ESP32-S3 CYD (`SDA=16`, `SCL=15`, `100 kHz`, `50 ms` timeout). Onboard excluded addresses: `0x18` (ES8311), `0x38` (FT6336U).
- **Dependencies:** Keep existing `platformio.ini` `lib_deps` unchanged (`TFT_eSPI`, `Adafruit GFX`, `Adafruit SSD1306`, `Adafruit BME280`, `Adafruit Unified Sensor`).
- **Git & Build (`AGENTS.md`):** Never work on `main`; separate branch per task; 1 commit per completed task using Conventional Commits; merge into `dev` only when requested; never auto-push; zero `Co-authored-by`; validate `pio run` before every commit.

---

## 4. Approaches Considered

| Approach | Summary | Trade-offs | Decision |
|---|---|---|---|
| **A — Native lightweight `Wire` drivers** | Keep existing `SSD1306` & `BME280` libs; write small, self-contained `Wire` drivers for all 9 new modules; harden shared bus & touch; show active-only cards in `TESTS`. | Zero library conflicts, fast builds, full control over `Wire` and error handling; ~80–150 LOC per driver. | **Selected** |
| **B — External library per module** | Add `Adafruit_BMP280`, `LiquidCrystal_I2C`, `RTClib`, `Adafruit_ADS1X15`, etc. to `platformio.ini`. | Less low-level register code, but many libs call `Wire.begin()` internally (breaking ESP32-S3 shared pins/touch) and bloat build time. | Rejected |
| **C — Small catalog + generic register dumper** | Dedicated drivers for 5–6 chips plus a generic `0x00–0x0F` hex dumper. | Broad fallback, but lacks real physical-unit verification for common sensors (lux, RTC, current, humidity). | Rejected |

---

## 5. Detailed Design

### 5.1 Touch FT6336 & Shared I2C Bus Hardening
- **STOP+START instead of Repeated Start:**
  - Change `I2CBus::readReg()` (and new `I2CBus::readRegs()`) from `Wire.endTransmission(false)` to `Wire.endTransmission(true)`.
  - Change `TouchFT6336::pollTap()` from `Wire.endTransmission(false)` to `Wire.endTransmission(true)`.
- **Runtime Fault Detection & Recovery:**
  - In `TouchFT6336`, track `consecutiveErrors_` and `totalErrors_`.
  - On any I2C read failure in `pollTap()`, increment both counters; on success, reset `consecutiveErrors_ = 0`.
  - When `consecutiveErrors_ >= 5`, set `available_ = false` so the recovery mechanism triggers.
  - In `main.cpp`, replace the single-shot `touchRecoveryAttempted` boolean with a non-blocking cooldown timer (`TOUCH_RECOVERY_INTERVAL_MS = 5000`). Whenever `!touch.isAvailable()` and the bus is not shorted, retry `touch.begin()` at most once every 5s and log the outcome to `logBuffer` (and USB `Serial`).
- **Diagnostic Visibility:**
  - Pass touch status (`bool touchOk`, `uint32_t touchErrors`) into `UiManager::renderIfNeeded()` (via a small `TouchStatus` struct).
  - Display `Touch FT6336: OK` or `Touch FT6336: OFF (err: N)` on the `DIAGNOSTICO` screen.
  - **(Builder call)** Also surface touch failure on `ScreenId::HOME` (inside the `DIAGNOSTICO` tile subtitle, e.g., `TOUCH OFF (err:N)` in warning/error color when `!touchOk`, falling back to `SDA:H  SCL:H` when `touchOk`), since a boot-time touch failure prevents tapping into `DIAGNOSTICO` or `SERIAL LOG`.

### 5.2 I2C Device Identification & Disambiguation (`i2c_bus.h` / `i2c_bus.cpp`)
- Add `enum class DeviceKind : uint8_t` to `I2CDeviceInfo`:
  `UNKNOWN`, `ONBOARD`, `SSD1306`, `BMP280`, `BME280`, `PCF8574_LCD`, `MPU6050`, `MPU6500`, `MPU9250`, `DS3231`, `ADS1115`, `BH1750`, `INA219`, `SHT3X`, `EEPROM_24C`.
- Add `I2CBus::readRegs(uint8_t addr, uint8_t reg, uint8_t* buf, size_t len)` using `Wire.endTransmission(true)`.
- Address disambiguation rules inside `identifyDevice()`:
  - `0x18`, `0x38`: `ONBOARD` (`ES8311 Audio [INT]`, `FT6336 Touch [INT]`).
  - `0x23`, `0x5C`: `BH1750`.
  - `0x27`, `0x3F`: `PCF8574_LCD` (`PCF8574/LCD`).
  - `0x3C`, `0x3D`: `SSD1306`.
  - `0x40`, `0x41`: `INA219` (confirm 2-byte read of reg `0x00`).
  - `0x44`, `0x45`: Probe `SHT3x` first (send status command `0xF3, 0x2D`, read 3 bytes, verify CRC-8). If valid -> `SHT3X`. Else if INA219 reg `0x00` reads 2 bytes cleanly -> `INA219`. Else `UNKNOWN`.
  - `0x48`–`0x4B`: `ADS1115`.
  - `0x50`–`0x57`: `EEPROM_24C` (`AT24Cxx EEPROM`).
  - `0x68`, `0x69`: Read `WHO_AM_I` (`0x75`). If `0x68` -> `MPU6050`; `0x70` -> `MPU6500`; `0x71` -> `MPU9250`. Else if `addr == 0x68`, read DS3231 seconds/minutes/hours (`0x00`–`0x02`) and validate BCD nibbles (sec < 60, min < 60) -> `DS3231`.
  - `0x76`, `0x77`: Read `0xD0`: `0x60` -> `BME280`; `0x58` -> `BMP280`.

### 5.3 Functional Testers (`include/testers/`, `src/testers/`)
All testers implement `DeviceTester`, detect via `dev.kind` (and `!dev.isOnboard`), never call `Wire.begin()`, and use non-blocking `millis()` intervals:

| Tester Class | Kind / Addr | Init & Periodic Update | Manual Test | Card Summary Example |
|---|---|---|---|---|
| `BMP280Tester` | `BMP280` (`0x76`/`0x77`) | Read 24-byte calib (`0x88`–`0x9F`), configure normal mode (`0xF4=0x27`, `0xF5=0xA0`), read temp + pressure every 1500ms | Force immediate sample & log | `Temp: 24.5C  Pres: 1012.3hPa` |
| `LcdPcf8574Tester` | `PCF8574_LCD` (`0x27`/`0x3F`) | Standard HD44780 4-bit init (P0=RS, P1=RW, P2=E, P3=BL, P4-P7=D4-D7), write 2 lines (`CYD I2C TESTER` / `LCD OK 0x27`), ping every 2000ms | Toggle backlight + increment counter on LCD | `LCD OK | Teste #2 BL:ON` |
| `Mpu6050Tester` | `MPU6050`/`6500`/`9250` (`0x68`/`0x69`) | Write `PWR_MGMT_1` (`0x6B`) = `0x00`, read accel XYZ + temp (`0x3B`, 8 bytes) every 1000ms | Immediate sample & log XYZ + temp | `A:0.02,-0.01,0.99g 28.1C` |
| `Ds3231Tester` | `DS3231` (`0x68`) | Read time (`0x00`–`0x06`) + temp (`0x11`–`0x12`) every 1000ms | Immediate read & log full date/time | `14:32:05  Temp: 25.2C` |
| `Ads1115Tester` | `ADS1115` (`0x48`–`0x4B`) | Trigger single-shot AIN0 (±4.096V, 128 SPS) every 1500ms (non-blocking: trigger then read on next poll >=15ms) | Read AIN0–AIN3 and log all 4 channels | `A0:1.65V A1:0.00V` |
| `Bh1750Tester` | `BH1750` (`0x23`/`0x5C`) | Send Power On (`0x01`) + Continuous H-Res (`0x10`), read 2 bytes (`raw / 1.2f`) every 1500ms | Immediate sample & log lux | `Luz: 342.5 lux` |
| `Ina219Tester` | `INA219` (`0x40`/`0x41`/`0x44`/`0x45`) | Write default config (`0x00` = `0x399F`), read bus voltage (`0x02`) and shunt voltage (`0x01`, 0.1Ω -> mA) every 1500ms | Immediate sample & log V/mA | `Bus: 5.02V  I: 124.5mA` |
| `Sht3xTester` | `SHT3X` (`0x44`/`0x45`) | Non-blocking trigger (`0x24, 0x00`) -> read 6 bytes + CRC-8 after >=20ms, every 2000ms | Trigger & log temp + humidity | `Temp: 25.1C  Umid: 58.4%` |
| `Eeprom24cTester` | `EEPROM_24C` (`0x50`–`0x57`) | **(Builder call)** Pure current-address sequential read (`Wire.requestFrom(addr, 4)` with no address write — guaranteed non-destructive on both 8-bit `AT24C01–16` and 16-bit `AT24C32–512`), ping every 2000ms | Re-read 4 sequential bytes & log hex | `Read: FF FF FF FF` |

*(Existing `SSD1306Tester` and `BME280Tester` remain unchanged except detecting via `DeviceKind` for consistency.)*

### 5.4 TestManager & `TESTS` Screen Pagination
- Increase `TestManager::MAX_TESTERS` from `8` to `16`.
- `TestManager::collectActiveCards(TestCardInfo* outCards, size_t maxCards)` returns **only ready/active testers** (sorted in registration order).
- `UiManager::drawTests()`:
  - When `cardCount == 0`: show clean empty state (`"Nenhum modulo testavel ativo"` + `"BMP/BME, LCD, OLED, MPU, etc."`).
  - When `1 <= cardCount <= 3`: render cards and full-width `TESTAR` button (same as today).
  - When `cardCount > 3`: paginate 3 cards per page (`testsPage_`), showing `< ANT`, `TESTAR`, `PROX >` buttons in the bottom bar and page indicator (`1/2`) in the header/subtitle.
- `UiManager::drawHome()`: `TESTES` tile subtitle shows `"%u ativo(s)"` when `cardCount > 0`, or `"Nenhum ativo"` when `0`.

---

## 6. What's Left to the Builder

- Task/branch breakdown following `AGENTS.md` (suggested order: 1. `fix/touch-shared-i2c-bus`, 2. `feat/i2c-catalog-and-tests-ui`, 3. `feat/bmp280-lcd-testers`, 4. `feat/i2c-sensor-testers`).
- Exact datasheet register constants, CRC-8 polynomial (`0x31`, init `0xFF`) for `SHT3x`, and Bosch `BMP280` integer/float compensation math.
- Compile validation with `pio run` after each task.
