# CLAUDE.md — Shipboard Roll/Pitch Monitor POC (project state & how to continue)

> Read this first. `AGENTS.md` holds the **original customer brief** (requirements 1–15). **This file holds the CURRENT state** — hardware as actually built, the live pin map, what's verified, and what's next. Where they differ, **this file wins for V1**.

## What this is
A low-cost **proof-of-concept** that **measures, displays, logs, and reports** ship roll & pitch, with threshold alarms and early-warning intent. **Hard scope guard:** NO control outputs of any kind (no stabilizers/ballast/fins/motors/lashing). Not marine-certified. Demo device only.

## Authoritative documents (in this folder)
- `Software_Design_Document.md` — the formal SDD: architecture, 14 firmware modules + their interfaces, data types, timing model, algorithms, traceability. **Build the firmware to this.**
- `UI_Design_OLED_v1.md` — the **V1** on-device UI for the 128×64 OLED (current hardware). `UI_Design_and_Controls.md` is the **V2** UI for the 2.0″ TFT (when it arrives).
- `POC_Implementation_Plan_Roll_Monitor.md` — phased plan, CSV log schemas, test plan, BOM.
- `Wiring_Connection_Guide.md` — wiring notes. Google Sheet `OLED_IMU_Enc_SD_LED_Buzzer_ESP32S3` is the live connection sheet.

## Hardware AS BUILT (V1) — current pin map (single source of truth)
MCU: **ESP32-S3 DevKitC-1** (N16R8). Flash via the **UART / CP2102** USB-C port.

| Subsystem | Signal | GPIO | Notes |
|---|---|---|---|
| I²C bus (OLED + MPU) | SDA | **11** | `Wire.begin(11,12)`, hardware I²C |
| | SCL | **12** | |
| OLED SSD1306 128×64 | addr | 0x3C | on the I²C bus above |
| MPU-6050 (accel/gyro) | addr | 0x68 | AD0→GND; shares I²C with OLED |
| Encoder | A / TRA | **4** | INPUT_PULLUP |
| | B / TRB | **5** | INPUT_PULLUP |
| | SW / PSH | **6** | knob press, LOW=pressed |
| Button | KEY0 | **7** | LOW=pressed |
| microSD (own SPI / FSPI) | SCK | **13** | `SPIClass spi(FSPI); spi.begin(13,15,14,10); SD.begin(10,spi);` |
| | MOSI | **14** | |
| | MISO | **15** | |
| | CS | **10** | |
| Status LEDs | Green / Yellow / Red | **38 / 39 / 40** | each via **330 Ω** → LED → GND (220 Ω = brighter) |
| Buzzer | SIG | **41** | module=direct; bare magnetic buzzer=NPN+1k base, 1N4148 flyback |
| Battery sense (optional, not wired yet) | ADC | 2 | ÷2 divider |
| DS3231 RTC (FUTURE, not yet) | 2nd I²C `Wire1` | SDA **8** / SCL **9** | RTC is also 0x68 → must be its own bus |

> This V1 map **supersedes SDD §9.1** (which assumed the TFT on SPI 11/12 and MPU on 8/9). The 2.0″ ST7789 TFT was **abandoned (faulty panel)**; the OLED took the I²C pins 11/12, the SD moved to its own SPI bus, and the encoder/KEY0 are still used from the old display board.

## Verified working ✓ (ALL V1 hardware confirmed)
- ✓ **`mpu6050_oled_encoder_test/mpu6050_oled_encoder_test.ino` is the golden reference** — it verifies the WHOLE V1 stack on the pin map below: OLED (SSD1306 0x3C, U8g2 **HW** I²C, `Wire.begin(11,12)`, I²C clock 50 kHz over jumpers), MPU-6050 (0x68, read via **raw Wire register access** — see `MPU_REG_*`, no MPU library needed), encoder turn/PSH, KEY0, microSD write+read (`/sd_test.csv`), and the **status LEDs (38/39/40) + buzzer (41)**.
- Reuse that sketch's proven init/read code in the real `sensor_driver`, `display_driver`, `sd_card_logger`, `alarm_manager`.
- Older probes are in other subfolders (`i2c_oled_encoder_test/`, `bringup_test/` = the abandoned SPI-TFT one) — ignore for V1.

## Build / flash — **Arduino IDE + arduino-cli are installed on this machine**, so Claude Code can compile & upload directly (no copy-paste). Board on the UART/CP2102 USB-C port.
```
arduino-cli core install esp32:esp32        # if not present
arduino-cli lib install "U8g2"              # OLED
arduino-cli lib install "PubSubClient"      # MQTT telemetry from Wi-Fi dashboard
# (MPU-6050 = raw Wire registers, SD/SPI/Wire/Wi-Fi/WebServer are bundled)
arduino-cli board list                      # find the port (CP2102 / usbserial / SLAB)
arduino-cli compile --fqbn esp32:esp32:esp32s3 <sketch_dir>
arduino-cli upload  -p <PORT> --fqbn esp32:esp32:esp32s3 <sketch_dir>
arduino-cli monitor -p <PORT> -c baudrate=115200
```
OLED uses U8g2 **hardware** I²C: `Wire.begin(11,12)`, clock 50 kHz (proven over jumpers). SD: start ~10–20 MHz. After each flash, ask the user what shows on the OLED / serial.

## Key decisions already locked
- MCU = ESP32-S3. IMU = MPU-6050 (accuracy ~±0.5–1° dynamic; ±0.1° is a final-product spec, out of scope).
- Defaults: roll warn/danger **15°/25°**, pitch **5°/8°**; sample/fuse **100 Hz**, log row **1 Hz**.
- Fusion = complementary filter α≈0.98. Period via upward zero-crossing (±0.5° hyst, amplitude gate).
- UI control model (same V1/V2): encoder **turn**=move/adjust, **press**=select, **press-hold**=calibrate; **KEY0**=back/acknowledge, **KEY0-hold**=contrast. Home has a **Simple** (date/time + roll/pitch) and **Full** variant.
- Alarm colour = R/Y/G LEDs + buzzer (OLED is mono); danger = blinking inverted banner + KEY0 ack.
- **Early-warning gap to close:** roll/pitch values alone aren't enough for the product's promise — add an **amplitude-trend / rising-roll detector** (derived from the roll time-series, no new sensors) + period + threshold events. This is the feature that makes "just roll & pitch" actually solve the stated problem.

## Suggested next steps (in order) — all hardware is verified, so go straight to firmware
1. Stand up the repo per SDD §14.2 (`firmware/`, `include/`, `drivers/`, `modules/`). Put the V1 pin map in `pins_config.h` (copy the `#define`s from the golden test sketch). Confirm it compiles for `esp32:esp32:esp32s3`.
2. Build the core loop by lifting proven code from `mpu6050_oled_encoder_test.ino`: `sensor_driver` (raw MPU reads) → `imu_calibration` → `sensor_fusion_filter` (complementary) → `pitch_roll_calculation`, rendering the **Simple Home** (date/time + roll/pitch) on the OLED. Flash & confirm live angles.
3. Add `threshold_detector` + `alarm_manager` (LEDs 38/39/40 + buzzer 41), then `period_calculation`, then the **amplitude-trend / rising-roll early-warning**.
4. `sd_card_logger` (CSV schemas from the plan; reuse the test's SD write/read) + `daily_report_generator`.
5. `configuration_manager` (NVS + config.json), `display_ui` Settings/Edit/Calibrate states, `watchdog/error_handler`.
6. Wi-Fi dashboard is now implemented in `firmware/roll_monitor/wifi_dashboard.*`: SoftAP/station setup, `/` dashboard, `/config`, `/api/live`, `/api/config`, and optional MQTT telemetry. OLED header shows the station IP when connected.
7. Later, when DS3231 arrives: `rtc_time_manager` on the 2nd I²C bus (8/9).

## Conventions
C++17, no dynamic allocation in the realtime loop after init; one module = one `.h/.cpp`; all tunables in `config.h`/`pins_config.h`. Full coding standards in SDD §14.3.
