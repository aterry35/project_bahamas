# Shipboard Roll & Pitch Monitor — Proof-of-Concept Implementation Plan

**Version:** 1.0 (POC) · **Date:** 13 June 2026 · **Prepared by:** Embedded systems / firmware / product engineering

> **Scope statement.** This is a **measure-display-log-report** demonstrator only. It is **NOT** an active stabilizer and generates **no** control output to ballast pumps, stabilizers, fins, motors, lashing systems, or any ship control. It is **not marine-certified** and is intended only for laboratory and trade-show/investor demonstrations. All marine-grade, certification, and active-control work is explicitly deferred to later product versions.

---

## Assumptions (used wherever the brief left a value open)

These are working assumptions so the POC is buildable today. Each is flagged again in **Section J** for customer confirmation. If a confirmed value differs, only configuration constants change — not the architecture.

| # | Parameter | Assumed POC value | Rationale |
|---|---|---|---|
| A1 | Roll **warning** threshold | 15° | Typical comfort/working-limit band on merchant vessels; easily reconfigurable. |
| A2 | Roll **danger** threshold | 25° | Onset of cargo/securing concern; demo-visible. |
| A3 | Pitch **warning / danger** | 5° / 8° | Pitch amplitudes are smaller than roll. |
| A4 | Logging rate (continuous log) | 10 Hz sample, **1 Hz row write** | Matches the concept image "~10 Hz update"; 1 Hz keeps daily file size manageable while preserving trend shape. |
| A5 | Internal sample/fusion rate | 100 Hz | Needed for clean period detection and smooth display. |
| A6 | Display | 1.3" OLED (SSD1306/SH1106, I²C) | Matches concept; COG "snake" plot rendered on PC dashboard. |
| A7 | Battery runtime target | ≥ 8 h continuous | One demo day on a single 18650. |
| A8 | Wi-Fi dashboard | Required (optional toggle), plus USB serial | ESP32-class part makes this nearly free. |
| A9 | Demo environment | Indoor, bench/tilt-rig, 0–40 °C | POC is not weatherized. |
| A10 | Accuracy target (POC) | **±0.5–1.0° dynamic**, ±0.2° static after calibration | True ±0.1° **dynamic** is a final-product/tactical-IMU spec, **out of reach for low-cost MEMS** — see Risk R1. |
| A11 | Yaw | Not required in POC (display roll & pitch only) | Per concept image "Yaw in future version". |

---

# A. Design Document Review

## A.1 Plain-engineering summary

The source report describes a **passive shipboard motion monitor**: a small box bolted to the vessel that continuously measures how much the ship rolls (side-to-side tilt) and pitches (bow-up/bow-down tilt), shows those angles to the crew, warns them with a traffic-light scheme when motion gets large, and logs the data for later analysis. It does not move anything on the ship — the captain decides what to do. The report spends most of its length on the *eventual marine product*: certifications (IEC 60945, IACS UR E10, SOLAS/MED Wheelmark, IEC 61162/NMEA, IEC 62443 cyber), marine-grade component grades (tactical IMUs, wide-temperature MCUs, IP66+ enclosures), and bridge-UI ergonomics (night dimming, anti-glare, MSC.302(87) alarm colours). It then carves out a deliberately **low-cost POC** built from off-the-shelf dev boards (ESP32 or Arduino, MPU-6050 IMU, SSD1306 OLED, 18650 + TP4056) whose only job is to **measure and present real-time pitch and roll**, with optional SD logging and Wi-Fi/serial streaming, plus a "proxy centre-of-gravity (COG)" 2-D visualization (roll on X, pitch on Y) showing a moving dot with a trail to reveal patterns like parametric rolling.

## A.2 Strong points

- **Scope discipline.** It clearly separates the passive POC from an active stabilizer, correctly noting active control would pull in IEC 61508 SIL-2/3 — a major cost/risk the POC avoids.
- **Realistic POC BOM.** ESP32 + MPU-6050 + SSD1306 + 18650/TP4056 is a proven, cheap, well-documented stack that can be assembled and demoed quickly.
- **Good "demo story."** The COG snake-trail and period measurement give an intuitive, visually compelling narrative for investors — better than a bare number readout.
- **Certification awareness up front.** Naming IEC 60945, IACS UR E10, NMEA 2000/IEC 61162 and cyber (IEC 62443, UR E26/E27) early prevents architectural dead-ends and reassures shipowners.
- **Honest limitations section.** It explicitly states the POC is 0–70 °C commercial-grade, not waterproof, and not type-approved.

## A.3 Missing points (gaps the POC plan must close)

- **No numeric thresholds, sample rate, or accuracy budget.** Warning/danger angles, logging rate, and an error budget are undefined → assumed here (A1–A5, A10).
- **No data schema.** "Store on SD in table format" is stated but no columns, file naming, or rotation policy — fully specified in **Section F**.
- **RTC not addressed.** Date/time is required for every record, but an ESP32 loses time on power-off without an RTC or network; the report never resolves this → **DS3231 specified (Section D)**.
- **Calibration procedure undefined.** "Zero-offset button" is mentioned but no offset/scale calibration, no startup self-test → defined in **Section E (imu_calibration)** and **Section G phase 4**.
- **Period algorithm unspecified.** "Detect axis crossings" is named but not how (debounce, hysteresis, min-amplitude gating) → defined in **Section E (period_calculation)**.
- **Power budget / runtime not computed.** No mAh estimate vs. target → addressed in **Section D notes** and **Section I power test**.
- **No failure handling** for missing SD, missing RTC, sensor dropout, low battery → **Section E watchdog/error_handler** and **Section I failure cases**.
- **No repo/firmware structure** → **Section H**.

## A.4 Unclear requirements (need customer confirmation — see Section J)

- "Resolve to **±0.1°**" — does this mean **static** resolution, or **dynamic** accuracy under ship motion? The two differ by an order of magnitude in sensor cost. (Assumed POC = ±0.5–1.0° dynamic.)
- "**Proxy COG**" — the report uses COG loosely; what is actually plotted is the **instantaneous roll/pitch tilt vector**, not a true centre-of-gravity. Confirm this is acceptable framing for the POC (it cannot compute real COG without ship loading/GM data, which is a Stage-2 input).
- Logging **rate and retention** (days kept on card, file rotation).
- Whether the **demo** must include the Wi-Fi dashboard live, or PC/USB plotting is sufficient.
- Whether the POC enclosure must **look like** the rendered concept (USB-C, status LEDs, branded face) or only prove function.

## A.5 Over-scoped items → move from POC to Version 2

| Item in report | Why it is not POC | Target version |
|---|---|---|
| Yaw / magnetometer / 9-axis heading | Not needed to show roll & pitch; adds calibration (hard-/soft-iron) burden | V2 |
| True predictive analytics (parametric/synchronous-roll *prediction*) | Requires GM, loading, wave-encounter data; POC can only *display* patterns, not predict | V2 |
| PC **simulation** module (route/weather what-if) | Explicitly V2 in the report | V2 |
| NMEA 0183/2000, RS-422/485, Ethernet, repeaters | Bridge integration, not demo function | V2/Product |
| GPS, anemometer, gyrocompass, loading/stability inputs | Stage-2 sensor fusion | V2 |
| IP66+ enclosure, conformal coat, isolated/surge power, wide-temp parts | Marine-grade product, not bench demo | Product |
| All certification (IEC 60945, UR E10, MED Wheelmark, IEC 62443, ATEX) | Deployable product only | Product |
| 3-D (time-axis) COG plot, data-centre, OTA, secure boot | Nice-to-have / product roadmap | V2/Product |

## A.6 Risk register (POC)

| ID | Area | Risk | Likelihood | Impact | Mitigation |
|---|---|---|---|---|---|
| R1 | Measurement accuracy | Customer expects ±0.1° **dynamic**; low-cost MEMS realistically gives ~±0.5–1° under motion | High | High | Set expectation now (A10); demo against an inclinometer/phone reference; offer BNO055 (on-chip fusion) for cleaner output; reserve ±0.1° for the tactical-IMU product. |
| R2 | Sensor drift | Gyro bias + temperature drift cause angle creep | Med | Med | Complementary/Kalman fusion (gyro corrected by accel gravity vector); periodic zero-offset; store calibration in NVS. |
| R3 | Vibration / linear accel | Tilt rig or hand motion injects translational accel that corrupts the accel-derived angle | Med | Med | Gyro-dominant fusion (α≈0.98); low-pass accel; gate period detection on min amplitude. |
| R4 | Power | Boost-converter brown-out crashes ESP32 during Wi-Fi TX bursts | Med | High | Adequate boost current (≥2 A) + bulk capacitance; brown-out detector; low-battery cutoff before logging corruption. |
| R5 | Data logging | SD write during power loss corrupts file/FAT | Med | High | Flush + close per row or per N rows; new file on boot; CRC/lastline check; write to temp then rename. |
| R6 | Time integrity | Wrong/looping timestamps if RTC missing or battery dead | Med | Med | DS3231 with coin cell; on-boot sanity check; flag `rtc_status` in every row; fall back to millis()+boot epoch. |
| R7 | Enclosure | Hand-built case looks unfinished for investors | Low | Med | 3-D printed case matching concept render; acrylic display window; clean cable management. |
| R8 | UI | OLED too small for the COG snake plot | Med | Low | Numerics + bars + status on OLED; full snake/trail on PC dashboard (as report suggests). |
| R9 | I²C bus contention | IMU + OLED + RTC share one bus; a stuck device hangs the bus | Low | Med | Unique addresses, bus timeout/recovery, put SD on SPI (separate bus). |

---

# B. Recommended POC Architecture (text block diagram)

```
                              ┌──────────────────────────────┐
            I²C (0x68/0x28)   │                              │
   ┌────────────────┐  SDA/SCL│         MICROCONTROLLER       │
   │  IMU            ├─────────┤   ESP32-S3 DevKit (dual-core │
   │  BNO055 / MPU-  │         │   240 MHz, FPU, Wi-Fi+BLE,   │
   │  6050  (accel+  │         │   native USB, 8 MB flash,    │
   │  gyro)          │         │   PSRAM)                     │
   └────────────────┘         │                              │
                              │  ── shared I²C bus ──┐        │
   ┌────────────────┐  I²C     │                      │        │
   │  RTC  DS3231    ├─────────┤ 0x68(RTC)/0x57(EEPROM)│       │
   │  + CR2032 coin  │         │                      │        │
   └────────────────┘         │                      │        │
                              │                      │        │
   ┌────────────────┐  I²C     │                      │        │
   │  OLED 1.3"      ├─────────┤ 0x3C                 │        │
   │  SSD1306/SH1106 │         │                      │        │
   └────────────────┘         │                      │        │
                              │                              │
   ┌────────────────┐  SPI     │  (separate SPI bus)          │
   │  microSD module├─────────┤ MOSI/MISO/SCK/CS             │
   │  (FAT32 card)  │         │                              │
   └────────────────┘         │                              │
                              │   GPIO                        │
   ┌────────────────┐         │   ┌── Green LED  (normal)     │
   │  STATUS / ALARM │◄────────┤   ├── Yellow LED (warning)    │
   │  R / Y / G LEDs │         │   ├── Red LED    (danger)     │
   │  + active buzzer│◄────────┤   └── Buzzer (PWM)            │
   └────────────────┘         │                              │
                              │   GPIO (pull-up, debounced)   │
   ┌────────────────┐         │   ┌── BTN1  Zero/Calibrate    │
   │  BUTTONS x2/3   ├────────►│   ├── BTN2  Ack-alarm / Menu  │
   │  (tactile)     │         │   └── BTN3  Mode (optional)    │
   └────────────────┘         │                              │
                              │   ADC (divider)               │
   ┌────────────────────────┐ │   └── Battery voltage sense    │
   │  POWER                  │ │                              │
   │  18650 Li-ion 3.7V      │ │   ── USB (native) ───────────┼──► [USB SERIAL OUT]
   │   └►TP4056 charge/prot   ├─┤      CSV / live stream to PC   │   (optional, for
   │       └►MT3608 boost 5V  │ │                              │    PC plotting)
   │           └► 5V rail ────┼─┘                              │
   │  Power switch (SPDT)     │     ── Wi-Fi (SoftAP/STA) ─────┼──► [WIFI DASHBOARD]
   └────────────────────────┘                                 │   (optional, http +
                              └──────────────────────────────┘    websocket COG plot)
```

**Bus allocation (avoids R9):** IMU, RTC, OLED on **I²C** (distinct addresses); microSD on its own **SPI** bus; LEDs/buzzer/buttons/battery-sense on GPIO/ADC. Optional paths (Wi-Fi dashboard, USB serial) are software-selectable and off by default to protect battery runtime.

---

# C. Microcontroller Recommendation

Requirements driving the choice: **I²C + SPI simultaneously**, SD logging, OLED, **Wi-Fi/BLE** for the dashboard, **hardware FPU** for sensor fusion, ≥200 KB RAM, mature libraries, and headroom for V2 (TFT, more sensors).

| Controller | Pros | Cons | Fit for this POC | Recommendation |
|---|---|---|---|---|
| **ESP32-S3** | Dual-core 240 MHz **+ FPU**; Wi-Fi + BLE; **native USB** (matches USB-C concept, easy serial streaming); 512 KB SRAM + PSRAM option; abundant GPIO; multiple I²C/SPI; huge library base (Arduino/ESP-IDF) | Slightly higher idle current than an AVR; needs 3.3 V logic care | **Excellent** — does everything with margin, native USB simplifies PC plotting, PSRAM buffers COG trail | ✅ **PRIMARY** |
| **ESP32 (classic)** | Same FPU/Wi-Fi/BLE/dual-core; most battle-tested ESP32, widest tutorials | No native USB (needs CP2102/CH340 bridge); fewer GPIO than S3 | **Excellent** — fully sufficient; the safest "it just works" option | ✅ **Drop-in fallback** if S3 board unavailable |
| **RP2040** (Pico) | Dual M0+, cheap, great PIO, good SPI/I²C | **No Wi-Fi** (need Pico **W**), **no FPU** (software float slows fusion), smaller ecosystem for IMU fusion | Workable (Pico W) but weaker for fusion + wireless | ⚠️ Secondary |
| **ESP8266** | Wi-Fi, cheap, mature | Single-core, **few GPIO** (can't comfortably host I²C+SPI+LEDs+buttons), no BLE, tight RAM | Too pin/RAM-constrained for this feature set | ❌ Not recommended |
| **Arduino Uno/Nano (ATmega328P)** | Dead-simple, 5 V robust, great for first sensor bring-up | **8-bit, no FPU, 2 KB RAM, no Wi-Fi**; can't hold fusion + SD + OLED + dashboard | Fine as a learning step only | ❌ Not for full POC |
| **"Shrike-lite"** | — | Not a recognized/available mainstream board; no public toolchain, libraries, or community; supply/risk unknown | Cannot de-risk a time-boxed POC on an unverified part | ❌ Excluded (no evidence of a real, sourceable part) |

**Decision:** **ESP32-S3 dev board** (e.g., ESP32-S3-DevKitC-1 or equivalent generic S3). It is the practical — not over-complicated — choice: one cheap part covers Wi-Fi dashboard, USB serial, FPU sensor fusion, and all three buses, with room for V2. **If an S3 board is not on hand, the classic ESP32 DevKit is a fully equivalent fallback** (only difference: add a USB-UART bridge, already present on most DevKits). *Note: "Shrike-lite" appears to be a non-standard name; no sourceable board was identified — confirm if the customer means a specific product, otherwise it is excluded.*

---

# D. Bill of Materials (POC)

Costs are indicative hobby/maker prices (USD, single-unit) for budgeting only.

| # | Subsystem | Part / example module | Qty | Purpose | Key spec | Interface | Reason for selection | Acceptable alternative | Est. cost (USD) |
|---|---|---|---|---|---|---|---|---|---|
| 1 | Controller | **ESP32-S3-DevKitC-1** | 1 | Brain: fusion, UI, logging, dashboard | 240 MHz dual-core, FPU, Wi-Fi/BLE, native USB | — | Covers all buses + wireless + USB with margin | ESP32 DevKit v1 (classic) | 8–14 |
| 2 | IMU | **Bosch BNO055** breakout | 1 | Roll/pitch via on-chip sensor fusion | 9-axis, internal fusion → absolute Euler angles, –40…+85 °C | I²C 0x28 | Clean, stable demo output with minimal fusion code | **MPU-6050** (budget, ~$3) or ICM-20948 (9-axis) | 18–35 |
| 3 | RTC | **DS3231** module (+ AT24C32) | 1 | Date/time for every record | TCXO ±2 ppm (≈±1 min/yr) | I²C 0x68 | Far more accurate & temp-stable than DS1307 | DS1307 (worse drift), PCF8523 | 3–7 |
| 4 | SD interface | microSD **SPI** module | 1 | Mount/log to card | 3.3 V level, SPI | SPI | Separate bus from I²C; simple FAT32 | Built-in slot on some TFTs | 2–5 |
| 5 | Storage | microSD card 16–32 GB, Class 10 | 1 | Holds daily + event + summary logs | FAT32, ≥10 MB/s | via #4 | Cheap, ample; smaller is fine | Any 8–32 GB card | 5–9 |
| 6 | Display | **1.3" OLED SSD1306/SH1106** | 1 | Local pitch/roll, bars, status, clock | 128×64, I²C, ~20 mA, no backlight | I²C 0x3C | High contrast, matches concept | 0.96" OLED (cheaper) / **2.4" SPI TFT ILI9341** (enables on-device snake plot) | 4–9 |
| 7 | Status LEDs | 5 mm LEDs **G/Y/R** (+ resistors) | 3 | Traffic-light alarm state | 220–330 Ω series | GPIO | Direct MSC.302(87)-style colour cue | Common-anode RGB LED | 1–2 |
| 8 | Audible alarm | **Active piezo buzzer** | 1 | Warning/danger sound | 3–5 V active | GPIO/PWM | Simple, loud enough for demo | Passive buzzer (PWM tones) | 1–2 |
| 9 | Buttons | Tactile push buttons | 2–3 | Zero/calibrate, Ack-alarm, mode | 6 mm, w/ pull-ups | GPIO | Required for calibration & ack | Single multi-press button | 1–2 |
| 10 | Battery | **18650 Li-ion**, 3000 mAh | 1 | Portable demo power | 3.7 V nom, protected cell | — | One-day runtime; ubiquitous | 2× AA holder (lower runtime) / LiPo pouch | 4–9 |
| 11 | Charger/protect | **TP4056 w/ DW01+FS8205** | 1 | Safe charge + over-dis/charge protect | CC/CV 1 A, USB-C in | inline | Standard, has protection variant | MCP73831 + separate protection | 1–3 |
| 12 | Boost converter | **MT3608** (or MP1584 buck if 5 V src) | 1 | 3.7 V → clean 5 V rail | ≥2 A, adj. output | power rail | Headroom for Wi-Fi TX bursts (R4) | Integrated 18650 5V shield | 1–3 |
| 13 | Power switch | SPDT slide/rocker switch | 1 | On/off | 2 A rated | inline | Per concept "POWER ON/OFF" | Latching push switch | 1 |
| 14 | USB cable | **USB-C** data cable | 1 | Charge + serial to PC | USB 2.0 data-capable | USB | Matches concept; data not just power | USB-A→C | 2–4 |
| 15 | Enclosure | 3-D printed / ABS project box ~110×80×45 mm | 1 | Houses build, demo aesthetics | Acrylic display window, cutouts | — | Matches concept render | Hammond ABS box | 6–20 |
| 16 | Mounting HW | M3/M5 standoffs, screws, M5 case feet | 1 set | Secure PCB & case to tilt rig | Nylon/steel | — | Vibration-secure, clean look | Adhesive standoffs | 2–5 |
| 17 | Wiring | Dupont jumpers / JST + protoboard or custom PCB | 1 set | Interconnect | 22–24 AWG | — | Fast bring-up; PCB for final demo | Soldered perfboard | 3–10 |
| 18 | Vibration mount (opt.) | Silicone anti-vibration grommets/standoffs | 1 set | Isolate IMU from rig buzz (R3) | M3 silicone | mechanical | Cleaner data during demo shake | Foam tape | 1–4 |
| 19 | Battery sense (opt.) | 2× resistor divider (100k/100k) | 1 | ADC battery voltage for summary | ÷2, into 3.3 V ADC | ADC | Enables battery_min/max_v logging | INA219 (I²C) | <1 |

**Indicative POC total (single unit): ~US$75–160** depending on IMU choice (MPU-6050 budget vs. BNO055) and enclosure. Build **2 units** (one spare) for demo resilience.

**Power-budget sanity (Assumption A7):** ESP32-S3 active + IMU + OLED + RTC + occasional SD write ≈ 90–140 mA average with Wi-Fi **off**; ~180–250 mA with Wi-Fi dashboard **on**. A 3000 mAh cell at ~85 % boost efficiency → roughly **~15–20 h** Wi-Fi-off, **~8–11 h** Wi-Fi-on → meets ≥8 h target. Confirm with the Section I runtime test.

## D.1 Procurement Links (shopping list)

Direct links are given for branded reference parts (Adafruit / Espressif via DigiKey). Commodity modules use **stable supplier search links** (less likely to 404 or go out of stock than a single product ID); pick any reputable seller meeting the Section D spec. Prices verified June 2026 where a direct page is cited; treat as indicative.

| # | Part | Primary source (link) | Alternative source (link) |
|---|---|---|---|
| 1 | ESP32-S3-DevKitC-1 (N8R8/N8) | [DigiKey — ESP32-S3-DEVKITC-1-N8](https://www.digikey.com/en/products/detail/espressif-systems/ESP32-S3-DEVKITC-1-N8/15199021) | [Mouser search](https://www.mouser.com/c/?q=ESP32-S3-DevKitC-1) · [Amazon search](https://www.amazon.com/s?k=ESP32-S3+DevKitC-1) |
| 1-alt | ESP32 DevKit v1 (classic fallback) | [Amazon search — ESP32 DevKitC](https://www.amazon.com/s?k=ESP32+DevKit+v1) | [DigiKey search](https://www.digikey.com/en/products/result?keywords=ESP32-DevKitC) |
| 2 | IMU — Bosch BNO055 (recommended) | [Adafruit #2472 — BNO055 9-DOF](https://www.adafruit.com/product/2472) | [Adafruit #4646 (STEMMA QT)](https://www.adafruit.com/product/4646) |
| 2-alt | IMU — MPU-6050 (budget) | [Adafruit search — MPU-6050](https://www.adafruit.com/?q=MPU-6050) | [Amazon search — GY-521 MPU-6050](https://www.amazon.com/s?k=GY-521+MPU-6050) |
| 3 | RTC — DS3231 (+ CR1220 coin cell) | [Adafruit #3013 — DS3231 RTC](https://www.adafruit.com/product/3013) | [Amazon search — DS3231 module](https://www.amazon.com/s?k=DS3231+RTC+module) |
| 4 | microSD breakout (SPI, 3.3 V) | [Adafruit #4682 — microSD SPI (3V)](https://www.adafruit.com/product/4682) | [Amazon search — microSD SPI module](https://www.amazon.com/s?k=micro+SD+card+module+SPI) |
| 5 | microSD card 16–32 GB Class 10 | [Amazon search — 32 GB microSD](https://www.amazon.com/s?k=32GB+microSD+class+10) | [DigiKey search](https://www.digikey.com/en/products/result?keywords=microSD%2032GB) |
| 6 | OLED 1.3" SSD1306/SH1106 (I²C) | [Amazon search — 1.3" I2C OLED](https://www.amazon.com/s?k=1.3+inch+I2C+OLED+SH1106) | [Adafruit search — OLED](https://www.adafruit.com/?q=OLED) |
| 6-alt | 2.4" SPI TFT ILI9341 (on-device COG plot) | [Amazon search — 2.4" ILI9341 SPI](https://www.amazon.com/s?k=2.4+inch+ILI9341+SPI+TFT) | [Adafruit search — ILI9341](https://www.adafruit.com/?q=ILI9341) |
| 7 | LEDs G/Y/R 5 mm + resistors | [Amazon search — 5mm LED resistor kit](https://www.amazon.com/s?k=5mm+LED+assortment+resistor+kit) | [DigiKey search](https://www.digikey.com/en/products/result?keywords=5mm%20LED%20kit) |
| 8 | Active piezo buzzer | [Amazon search — active buzzer 5V](https://www.amazon.com/s?k=active+buzzer+5V+module) | [DigiKey search](https://www.digikey.com/en/products/result?keywords=piezo%20buzzer) |
| 9 | Tactile push buttons | [Amazon search — tactile button kit](https://www.amazon.com/s?k=tactile+push+button+assortment) | [DigiKey search](https://www.digikey.com/en/products/result?keywords=tactile%20switch) |
| 10 | 18650 Li-ion 3000 mAh (protected) | [Amazon search — protected 18650 3000mAh](https://www.amazon.com/s?k=protected+18650+3000mAh) | [Amazon search — 18650 holder](https://www.amazon.com/s?k=18650+battery+holder) |
| 11 | TP4056 charger w/ protection (USB-C) | [Amazon search — TP4056 USB-C protection](https://www.amazon.com/s?k=TP4056+USB-C+protection+module) | [DigiKey search](https://www.digikey.com/en/products/result?keywords=TP4056) |
| 12 | MT3608 boost converter | [Amazon search — MT3608 boost](https://www.amazon.com/s?k=MT3608+boost+converter) | [DigiKey search](https://www.digikey.com/en/products/result?keywords=MT3608) |
| 13 | SPDT power switch | [Amazon search — panel mount switch](https://www.amazon.com/s?k=SPDT+panel+mount+switch) | [DigiKey search](https://www.digikey.com/en/products/result?keywords=SPDT%20switch) |
| 14 | USB-C data cable | [Amazon search — USB-C data cable](https://www.amazon.com/s?k=USB-C+data+cable) | — |
| 15 | Enclosure (3-D print / ABS box) | [Amazon search — ABS project box 110x80x45](https://www.amazon.com/s?k=ABS+project+box+110x80x45) | [Hammond search — DigiKey](https://www.digikey.com/en/products/result?keywords=Hammond%20enclosure%20ABS) |
| 16 | M3/M5 standoffs & screws | [Amazon search — M3 standoff kit](https://www.amazon.com/s?k=M3+brass+standoff+kit) | [DigiKey search](https://www.digikey.com/en/products/result?keywords=M3%20standoff) |
| 17 | Jumper wires / JST / protoboard | [Amazon search — Dupont jumper kit](https://www.amazon.com/s?k=dupont+jumper+wire+kit) | [Amazon search — protoboard](https://www.amazon.com/s?k=prototype+PCB+board) |
| 18 | Silicone anti-vibration standoffs (opt.) | [Amazon search — M3 silicone standoff](https://www.amazon.com/s?k=M3+silicone+vibration+standoff) | — |
| 19 | Resistors for battery divider (opt.) | [Amazon search — 100k resistor](https://www.amazon.com/s?k=100k+ohm+resistor+1%25) | [DigiKey search](https://www.digikey.com/en/products/result?keywords=100k%20resistor) |

> **Sourcing note for client:** For a polished demo, the **Adafruit BNO055 + DS3231 + microSD** combination (links above) gives the most reliable, well-documented build. The budget path (MPU-6050 + generic modules from Amazon) cuts unit cost to the low end of the Section D range but needs more firmware tuning. Buy **two complete sets** so there is a spare on demo day.

---

# E. Firmware Architecture

**Style:** cooperative super-loop with a fixed-rate scheduler (100 Hz sample/fusion tick; 10 Hz display; 1 Hz log row; events asynchronous). On ESP32 the Wi-Fi dashboard runs on a separate core/task so logging is never starved. Configuration lives in NVS (flash) and a human-editable `config.json` on the SD card. A hardware + software watchdog guards the main loop.

### Module map (data flow)

```
sensor_driver → imu_calibration → sensor_fusion_filter → pitch_roll_calculation ─┬─► threshold_detector → alarm_manager → (LEDs/buzzer/display)
                                                                                 ├─► period_calculation ─┐
rtc_time_manager ──────────────────────────────────────────────(timestamps)─────┼────────────────────────┼─► sd_card_logger → daily_report_generator
configuration_manager ──(thresholds, rates, cal)──► (all modules)                └─► display_ui            └─► wifi_dashboard / serial_streamer
watchdog/error_handler ──(monitors all; safe-state on fault)
```

### E.1 `sensor_driver`
- **Does:** Initializes and reads the IMU over I²C; provides raw accel (g) and gyro (°/s) at 100 Hz; handles bus timeouts/re-init.
- **Inputs:** I²C bus, sensor config (range, ODR).
- **Outputs:** `imu_raw_t {ax,ay,az,gx,gy,gz,ok}`.
- **Main fns:** `imu_init()`, `imu_read()`, `imu_present()`, `imu_recover()`.
- **Failure handling:** On read failure → set `ok=false`, retry N times, attempt bus reset; after threshold → signal `error_handler` (SENSOR_FAULT), freeze last-good value, display "SENSOR ERR".

### E.2 `imu_calibration`
- **Does:** Zero-reference (level the rig → capture offset), accel/gyro **offset & scale** calibration, and **startup self-test**.
- **Inputs:** raw IMU, BTN1 (zero), stored cal from NVS.
- **Outputs:** `cal_t {accel_bias[3], gyro_bias[3], accel_scale[3], zero_roll, zero_pitch}`; self-test pass/fail.
- **Main fns:** `cal_load()/cal_save()`, `cal_zero_now()`, `cal_gyro_bias()` (average while still), `selftest_run()` (checks IMU id, sane gravity ≈1 g, gyro near 0 at rest, RTC ticking, SD writable).
- **Failure handling:** If self-test fails → block logging, show which subsystem failed, allow demo to continue read-only; never overwrite good cal with a failed run.

### E.3 `sensor_fusion_filter`
- **Does:** Fuses gyro (fast, drifty) + accel (slow, gravity-referenced) into stable angles. **Complementary filter** (α≈0.98) default; Kalman optional. If **BNO055** is used, read its on-chip fused Euler angles directly and skip the filter.
- **Inputs:** calibrated IMU, dt.
- **Outputs:** `attitude_t {roll_deg, pitch_deg, roll_rate_dps, pitch_rate_dps}`.
- **Main fns:** `fusion_update(imu,dt)`, `fusion_reset()`.
- **Failure handling:** Clamp dt (reject jitter spikes); on NaN/overflow → reset filter to accel-only seed; raise drift flag if gyro bias grows.

### E.4 `pitch_roll_calculation`
- **Does:** Applies zero-offset, sign/axis convention (pitch + = bow up; roll + = starboard), exposes display-ready values.
- **Inputs:** `attitude_t`, `cal_t` zero refs.
- **Outputs:** final `roll_deg`, `pitch_deg`, rates.
- **Main fns:** `compute_angles()`, `apply_zero()`.
- **Failure handling:** Range-check (±90°); flag implausible jumps.

### E.5 `threshold_detector`
- **Does:** Compares roll/pitch (magnitude) to **warning** and **danger** limits with **hysteresis + debounce**; classifies status NORMAL/WARNING/DANGER; opens/closes events.
- **Inputs:** angles, thresholds from config.
- **Outputs:** `status` enum; event start/stop signals with peak tracking.
- **Main fns:** `threshold_eval()`, `event_open()/event_update()/event_close()`.
- **Failure handling:** Hysteresis (e.g., clear at threshold−2°) prevents chatter; minimum event duration filters spikes.

### E.6 `period_calculation`
- **Does:** Measures roll & pitch **oscillation period** via **upward zero-crossing** timing (with hysteresis band ±0.5° and a minimum-amplitude gate so noise at rest doesn't register); reports rolling-average period.
- **Inputs:** angle stream, timestamps (millis).
- **Outputs:** `roll_period_sec`, `pitch_period_sec`.
- **Main fns:** `period_update(angle, t)`, `period_get()`.
- **Failure handling:** If amplitude < gate → output 0/"n/a"; reject implausible periods (<1 s or >60 s); time from monotonic millis(), not RTC.

### E.7 `rtc_time_manager`
- **Does:** Provides date/time for every record; sets RTC from build/NTP; sanity-checks the clock.
- **Inputs:** DS3231 (I²C), optional NTP when Wi-Fi up.
- **Outputs:** `timestamp` (ISO-8601 + epoch), `date`, `time`, `rtc_status`.
- **Main fns:** `rtc_init()`, `rtc_now()`, `rtc_set()`, `rtc_valid()`.
- **Failure handling:** If RTC absent/invalid → fall back to `millis()`+boot epoch, set `rtc_status=NO_RTC` and stamp every row so post-processing knows time is relative.

### E.8 `sd_card_logger`
- **Does:** Opens/rotates daily files; appends continuous rows (1 Hz), event rows, summary rows; CSV format; safe flush.
- **Inputs:** records from above, RTC.
- **Outputs:** `/logs/YYYY-MM-DD_continuous.csv`, `/logs/events.csv`, `/logs/daily_summary.csv`.
- **Main fns:** `sd_init()`, `log_continuous_row()`, `log_event_row()`, `log_summary_row()`, `sd_flush()`, `rotate_daily()`.
- **Failure handling:** If no card/write fail → set `sd_status=ERR`, buffer last rows in RAM ring, keep displaying/alarming; write header + reopen on card reinsert; flush+close each write to survive power loss (R5).

### E.9 `daily_report_generator`
- **Does:** Aggregates the day's data into one summary row at rollover/midnight (max/avg roll & pitch, max periods, event counts, battery min/max, sd_status).
- **Inputs:** running daily accumulators.
- **Outputs:** one row to `daily_summary.csv`.
- **Main fns:** `accum_update()`, `summary_emit()`, `accum_reset()`.
- **Failure handling:** On unexpected reboot, persist partial accumulators to NVS each minute so the day isn't lost; mark partial days.

### E.10 `display_ui`
- **Does:** Renders OLED screens: (1) big pitch/roll numerics + bar graphs + status word + clock; (2) period screen; (3) mini roll-vs-pitch dot. Adjustable brightness (night-dim nod to bridge ergonomics).
- **Inputs:** angles, periods, status, time, button/menu state.
- **Outputs:** OLED frames.
- **Main fns:** `ui_init()`, `ui_render()`, `ui_next_screen()`, `ui_set_brightness()`.
- **Failure handling:** If OLED I²C fails → continue logging/alarms headless, retry init; never block main loop on display.

### E.11 `alarm_manager`
- **Does:** Drives **Green/Yellow/Red** LEDs and buzzer from status; flashes red on danger; supports **acknowledge** (silence buzzer, keep LED) per MSC.302(87) colour semantics.
- **Inputs:** status, BTN2 (ack).
- **Outputs:** LED states, buzzer PWM.
- **Main fns:** `alarm_set(status)`, `alarm_ack()`, `alarm_tick()`.
- **Failure handling:** Fail-loud on danger; on ambiguous state default to most severe; buzzer auto-times-out but LED persists until cleared.

### E.12 `wifi_dashboard` / `serial_streamer`
- **Does:** (Wi-Fi) SoftAP/STA hosting an HTTP page + WebSocket pushing live roll/pitch/period and the **COG snake trail** (roll=X, pitch=Y) for PC/tablet; (Serial) streams CSV-compatible lines over native USB for PC plotting (e.g., Python/Serial-Plotter/Excel).
- **Inputs:** live attitude/status, config (enable flag).
- **Outputs:** WebSocket/JSON frames; USB CSV stream.
- **Main fns:** `net_start()/net_stop()`, `ws_push()`, `serial_stream_row()`.
- **Failure handling:** Runs on its own task — if Wi-Fi drops, core logging/UI unaffected; auto-reconnect; disabled by default to protect battery (A7).

### E.13 `configuration_manager`
- **Does:** Loads/saves thresholds, sample/log rates, axis signs, calibration, Wi-Fi creds, alarm settings from NVS + `config.json`.
- **Inputs:** NVS, SD config file, button menu.
- **Outputs:** validated `config_t` to all modules.
- **Main fns:** `cfg_load()`, `cfg_save()`, `cfg_validate()`, `cfg_default()`.
- **Failure handling:** Schema/range validation; fall back to safe defaults on corrupt config; keep a `config.bak`.

### E.14 `watchdog` / `error_handler`
- **Does:** Hardware watchdog (auto-reboot on hang) + software health monitor; central error codes, status flags, and safe-state policy.
- **Inputs:** heartbeats/health from every module.
- **Outputs:** reboot, error log to SD, status flag in CSV `status` field, on-screen error.
- **Main fns:** `wdt_init()`, `wdt_feed()`, `err_raise(code)`, `enter_safe_state()`.
- **Failure handling:** This *is* the failure handler — logs the fault cause across reboot, never enters a state that drives any control output (there are none by design).

---

# F. Data Logging Format

**File layout on card:**
```
/logs/2026-06-13_continuous.csv     ← one per day, 1 Hz rows
/logs/events.csv                    ← appended, one row per threshold event
/logs/daily_summary.csv             ← one row per day
/config.json                        ← editable settings
/errors.log                         ← fault log
```
Conventions: angles in **degrees**, rates in **°/s (dps)**, accel in **g**, periods in **seconds**, `status` ∈ {NORMAL, WARNING, DANGER, SENSOR_ERR}, `event_id` = 0 when no active event. Times are ISO-8601 local from DS3231.

### F.1 Continuous daily log — `YYYY-MM-DD_continuous.csv`
Columns: `timestamp,date,time,roll_deg,pitch_deg,roll_rate_dps,pitch_rate_dps,accel_x_g,accel_y_g,accel_z_g,roll_period_sec,pitch_period_sec,status,event_id`

```csv
timestamp,date,time,roll_deg,pitch_deg,roll_rate_dps,pitch_rate_dps,accel_x_g,accel_y_g,accel_z_g,roll_period_sec,pitch_period_sec,status,event_id
2026-06-13T08:00:00,2026-06-13,08:00:00,2.3,-1.6,4.1,-2.0,0.041,-0.028,0.998,9.8,7.2,NORMAL,0
2026-06-13T08:00:01,2026-06-13,08:00:01,6.8,-2.1,11.5,-3.4,0.118,-0.037,0.991,9.8,7.2,NORMAL,0
2026-06-13T08:00:02,2026-06-13,08:00:02,12.4,-3.0,15.2,-4.1,0.215,-0.052,0.975,9.9,7.1,NORMAL,0
2026-06-13T08:00:03,2026-06-13,08:00:03,16.9,-3.4,9.7,-1.8,0.291,-0.059,0.954,9.9,7.1,WARNING,1001
2026-06-13T08:00:04,2026-06-13,08:00:04,19.2,-2.7,-6.3,2.2,0.329,-0.047,0.943,10.0,7.0,WARNING,1001
```

### F.2 Threshold event log — `events.csv`
Columns: `event_id,start_timestamp,end_timestamp,max_roll_deg,max_pitch_deg,roll_threshold_deg,pitch_threshold_deg,event_duration_sec,event_type,status`

```csv
event_id,start_timestamp,end_timestamp,max_roll_deg,max_pitch_deg,roll_threshold_deg,pitch_threshold_deg,event_duration_sec,event_type,status
1001,2026-06-13T08:00:03,2026-06-13T08:00:21,22.6,-3.4,15.0,5.0,18,ROLL_WARNING,WARNING
1002,2026-06-13T09:14:55,2026-06-13T09:15:12,27.8,-4.1,15.0,5.0,17,ROLL_DANGER,DANGER
1003,2026-06-13T11:02:08,2026-06-13T11:02:19,9.2,6.3,15.0,5.0,11,PITCH_WARNING,WARNING
1004,2026-06-13T13:40:31,2026-06-13T13:41:05,18.4,8.7,15.0,5.0,34,ROLL+PITCH_DANGER,DANGER
1005,2026-06-13T16:25:47,2026-06-13T16:25:58,16.1,-2.2,15.0,5.0,11,ROLL_WARNING,WARNING
```

### F.3 Daily summary report — `daily_summary.csv`
Columns: `date,total_runtime_min,max_roll_deg,max_pitch_deg,avg_roll_deg,avg_pitch_deg,max_roll_period_sec,max_pitch_period_sec,total_warning_events,total_danger_events,sd_status,battery_min_v,battery_max_v`

```csv
date,total_runtime_min,max_roll_deg,max_pitch_deg,avg_roll_deg,avg_pitch_deg,max_roll_period_sec,max_pitch_period_sec,total_warning_events,total_danger_events,sd_status,battery_min_v,battery_max_v
2026-06-09,612,18.7,6.1,4.2,1.3,11.4,8.0,5,0,OK,3.62,4.15
2026-06-10,640,24.3,7.4,5.0,1.8,12.1,8.3,9,1,OK,3.58,4.16
2026-06-11,598,15.2,5.2,3.6,1.1,10.9,7.6,3,0,OK,3.66,4.14
2026-06-12,655,29.1,8.9,6.1,2.4,12.8,8.6,12,3,OK,3.55,4.17
2026-06-13,470,27.8,8.7,5.4,2.0,12.5,8.4,4,2,OK,3.60,4.16
```

---

# G. Implementation Plan (phased)

Effort is in engineer-days for one embedded engineer; total ≈ **22–32 days** (~4.5–6.5 weeks) including a hardware order-lead gap. Phases 4–9 are the core; 11 is optional.

### Phase 1 — Requirement freeze
- **Objective:** Lock thresholds, rates, accuracy expectation, demo scope. **Tasks:** Get Section J answers or ratify assumptions; sign off scope (no control output). **Deliverable:** Approved requirement sheet + config defaults. **Effort:** 0.5–1 d. **Risks:** Ambiguous ±0.1° expectation (R1) — resolve before ordering the IMU.

### Phase 2 — Hardware selection & ordering
- **Objective:** Procure BOM. **Tasks:** Place orders (2 sets), choose IMU (BNO055 vs MPU-6050), source enclosure/print. **Deliverable:** Parts in hand. **Effort:** 0.5 d work + **5–15 d shipping lead**. **Risks:** Lead time / counterfeit modules — order from reputable suppliers, buy spares.

### Phase 3 — Breadboard prototype
- **Objective:** Wire IMU+OLED+RTC (I²C) and SD (SPI); blink/serial bring-up. **Tasks:** Address scan, power rails, level checks. **Deliverable:** All devices enumerate on the bus. **Effort:** 1 d. **Risks:** I²C address clash / wiring (R9) — scan first.

### Phase 4 — Sensor reading & calibration
- **Objective:** Stable raw + calibrated IMU data; self-test. **Tasks:** `sensor_driver`, `imu_calibration`, gyro-bias capture, zero button, NVS store. **Deliverable:** Repeatable calibrated readings; self-test pass. **Effort:** 2–3 d. **Risks:** Drift/noise (R2/R3) — average-at-rest, low-pass accel.

### Phase 5 — Pitch/roll calculation
- **Objective:** Stable fused angles. **Tasks:** `sensor_fusion_filter` (complementary; or BNO055 direct), axis/sign convention, range checks. **Deliverable:** Angles tracking a reference inclinometer within target. **Effort:** 2–3 d. **Risks:** Linear-accel corruption (R3) — gyro-dominant α tuning.

### Phase 6 — Display UI
- **Objective:** Local readout. **Tasks:** `display_ui` numerics+bars+status+clock, brightness, screen cycling, mini dot. **Deliverable:** Readable OLED demo screen. **Effort:** 2 d. **Risks:** OLED too small for snake plot (R8) — push trail to PC.

### Phase 7 — SD card logging
- **Objective:** Continuous CSV at 1 Hz. **Tasks:** `sd_card_logger`, file rotation, safe flush, header on new file. **Deliverable:** Valid `*_continuous.csv` openable in Excel. **Effort:** 2 d. **Risks:** Corruption on power loss (R5) — flush+close, temp-then-rename.

### Phase 8 — RTC timestamp integration
- **Objective:** Real date/time on every row. **Tasks:** `rtc_time_manager`, set-time, sanity check, fallback. **Deliverable:** Timestamped rows; `rtc_status` flag. **Effort:** 1 d. **Risks:** Dead coin cell / no RTC (R6) — fallback path.

### Phase 9 — Threshold event detection
- **Objective:** Warning/danger events + alarms. **Tasks:** `threshold_detector`, `period_calculation`, `alarm_manager` (G/Y/R + buzzer + ack), `events.csv`. **Deliverable:** Alarms fire at thresholds; events logged with peaks/duration. **Effort:** 2–3 d. **Risks:** Alarm chatter — hysteresis + min-duration.

### Phase 10 — Daily report generation
- **Objective:** One summary row/day. **Tasks:** `daily_report_generator` accumulators, rollover, battery min/max via ADC. **Deliverable:** `daily_summary.csv`. **Effort:** 1–2 d. **Risks:** Lost day on reboot — periodic NVS persist.

### Phase 11 — Optional Wi-Fi / PC dashboard
- **Objective:** Live remote view + COG snake. **Tasks:** `wifi_dashboard` (HTTP+WebSocket, roll=X/pitch=Y trail) and/or `serial_streamer` + a small Python/HTML plotter. **Deliverable:** Browser/PC live plot. **Effort:** 2–3 d. **Risks:** Wi-Fi brown-out (R4) — separate task/core, boost headroom.

### Phase 12 — Enclosure build
- **Objective:** Presentable device. **Tasks:** Mount PCB/standoffs, display window, switch/USB/LED cutouts, vibration grommets, cable tidy. **Deliverable:** Assembled unit matching concept. **Effort:** 1–2 d. **Risks:** Fit/finish (R7) — print test-fit early.

### Phase 13 — Demo preparation
- **Objective:** Reliable show. **Tasks:** Build tilt rig, demo script (rock → warning → danger → ack → show logs/plot), charge spare unit, reset-to-known-state button. **Deliverable:** Rehearsed demo + spare. **Effort:** 1 d. **Risks:** Live-demo failure — spare unit + pre-recorded fallback.

### Phase 14 — Test & validation
- **Objective:** Prove it works (Section I). **Tasks:** Execute full test plan, log results, fix defects. **Deliverable:** Signed test report. **Effort:** 2 d. **Risks:** Late defects — keep a day of slack.

---

# H. Project Structure

```
ship-roll-monitor-poc/
├── firmware/
│   ├── platformio.ini            # board=esp32-s3, libs pinned (PlatformIO recommended)
│   ├── src/
│   │   └── main.cpp              # setup() + scheduler super-loop
│   ├── include/
│   │   └── config_defaults.h     # default thresholds, rates, pin map
│   ├── drivers/
│   │   ├── sensor_driver.*        # IMU I²C
│   │   ├── rtc_driver.*           # DS3231
│   │   ├── sd_driver.*            # SPI card
│   │   └── display_driver.*       # SSD1306
│   ├── modules/
│   │   ├── imu_calibration.*
│   │   ├── sensor_fusion_filter.*
│   │   ├── pitch_roll_calculation.*
│   │   ├── threshold_detector.*
│   │   ├── period_calculation.*
│   │   ├── rtc_time_manager.*
│   │   ├── sd_card_logger.*
│   │   ├── daily_report_generator.*
│   │   ├── display_ui.*
│   │   ├── alarm_manager.*
│   │   ├── wifi_dashboard.* / serial_streamer.*
│   │   ├── configuration_manager.*
│   │   └── error_handler.*        # + watchdog
│   └── config/
│       └── config.example.json    # editable runtime settings
├── docs/
│   ├── design_review.md           # this document
│   ├── block_diagram.png
│   ├── pin_map.md
│   └── calibration_procedure.md
├── test_data/
│   ├── sample_continuous.csv      # the Section F examples
│   ├── sample_events.csv
│   └── sample_daily_summary.csv
├── dashboard/
│   ├── index.html                 # Wi-Fi live page (WebSocket)
│   ├── app.js                     # roll/pitch readout + COG snake plot
│   └── pc_plotter.py              # USB-serial → matplotlib/CSV
├── bom/
│   └── bom.csv                    # Section D as a sheet
├── mechanical/
│   ├── enclosure.stl / .step      # 3-D print files
│   └── assembly_notes.md
└── README.md                      # build, flash, wiring, demo steps
```

**Folder roles:** `firmware/drivers` = hardware-touching code (swap a sensor here only); `firmware/modules` = portable logic (fusion, thresholds, logging — unit-testable on host); `firmware/config` + `include` = tunables, no logic; `docs` = design/calibration/pinout; `test_data` = reference CSVs + recorded demo data; `dashboard` = optional PC/Wi-Fi viewer; `bom` = sourcing; `mechanical` = enclosure CAD/print; `README` = the single source of "how to build and demo this."

---

# I. Test Plan

Status mapping: **PASS** = criterion met; record measured value. Run on both built units.

| # | Test | Procedure | Pass criteria |
|---|---|---|---|
| 1 | Sensor connectivity | Power on; I²C scan; read IMU ID | IMU/RTC/OLED ACK at expected addresses; valid IMU WHO_AM_I; no bus errors over 5 min |
| 2 | Static angle | Place on calibrated wedge/inclinometer at 0°, ±10°, ±20°, ±30° roll & pitch | Reading within **±0.5°** of reference after zero-cal (static) |
| 3 | Manual tilt (dynamic) | Rock on tilt rig ~±20°, ~8–10 s period | Angles track smoothly, no spikes; roll_period within **±10 %** of stopwatch |
| 4 | Threshold alarm | Tilt past warning then danger; press Ack | Green→Yellow at warn, →Red(+buzzer) at danger; Ack silences buzzer, LED holds; event row written |
| 5 | SD write/read | Log 10 min; remove card; open on PC | File parses in Excel/Python; rows monotonic in time; no truncated/garbled lines |
| 6 | RTC timestamp | Set time; power-cycle; log again | Time continues correctly across reboot; timestamps match wall clock within 2 s; `rtc_status=OK` |
| 7 | Power/battery runtime | Full charge; run continuous (Wi-Fi off then on) | ≥ **8 h** in target config; logs `battery_min/max_v`; no brown-out reset |
| 8 | Long-duration logging | Run ≥ 12 h unattended | No crash/hang; watchdog count = 0; daily_summary row generated at rollover |
| 9 | Data import / graph | Import all 3 CSVs into Excel & Python | Plots render (roll/pitch vs time, COG roll-vs-pitch trail) without manual fixups |
| 10 | Failure: SD missing | Boot with no card | Device runs, displays/alarms work, `sd_status=ERR` shown & logged; auto-recovers on insert |
| 11 | Failure: RTC missing | Disconnect/dead coin cell | Falls back to relative time, `rtc_status=NO_RTC`, no crash |
| 12 | Failure: sensor disconnected | Unplug IMU during run | "SENSOR ERR" shown, status=SENSOR_ERR logged, no crash, recovers on reconnect |
| 13 | Failure: low battery | Drain toward cutoff | Low-batt warning before unsafe voltage; clean stop/flush, no file corruption |
| 14 | Calibration / self-test | Run startup self-test; do zero-cal | Self-test reports each subsystem; zero-cal brings level reading to 0.0±0.2°, persists across reboot |

---

# J. Questions / Information Needed from Customer

Answers will replace the working assumptions (A1–A11). Until then, the assumed values are used.

1. **Roll warning threshold** — confirm value? (*assumed 15°*)
2. **Pitch warning threshold** — confirm value? (*assumed 5°*)
3. **Danger thresholds** (roll / pitch) — confirm? (*assumed 25° / 8°*)
4. **Logging rate** — sample & row-write rate, and how many days retained on card? (*assumed 100 Hz internal, 1 Hz logged*)
5. **Display size/type** — 0.96"/1.3" OLED sufficient, or larger TFT for on-device COG plot? (*assumed 1.3" OLED*)
6. **Battery runtime target** — hours per demo session? (*assumed ≥8 h*)
7. **Wi-Fi dashboard required** for the demo, or optional? (*assumed required-but-toggleable*)
8. **PC graphing required** (USB serial / Python)? (*assumed yes*)
9. **Expected demo environment** — bench/trade-show indoors, or any on-vessel showing? (*assumed indoor bench*)
10. **Budget target** for the POC build (per unit / total)? (*assumed ~US$75–160/unit, no hard cap*)
11. **Look like a final product or only prove function?** Does the enclosure need to match the concept render (USB-C, branded face, status LEDs)? (*assumed functional + reasonably presentable*)
12. **Yaw in POC or future only?** (*assumed future — roll & pitch only*)
13. **±0.1° accuracy — POC or final product only, and static or dynamic?** This is the single biggest cost/expectation driver (Risk R1). Low-cost MEMS realistically delivers ~±0.5–1° dynamic; true ±0.1° dynamic needs a tactical-grade IMU reserved for the final product. (*assumed final-product-only; POC targets ±0.5–1° dynamic*)

---

## Appendix — POC vs. Final Product (clear separation)

| Aspect | **POC (this document)** | **Final marine product (deferred)** |
|---|---|---|
| Purpose | Measure/display/log/report; demo only | Type-approved shipboard instrument |
| Control output | **None** | Still passive (active control = separate SIL-2/3 program) |
| MCU | ESP32-S3 dev board | Automotive/industrial Cortex-M7, –40…+105 °C, ECC, watchdog |
| IMU | MPU-6050 / BNO055 (±0.5–1°) | Tactical-grade quartz-MEMS/FOG (≤1°/hr bias, ±0.1°) |
| Enclosure | 3-D printed plastic, splash-only | IP66/67 Al/SS, conformal coat, sealed connectors |
| Power | 18650 + TP4056 + boost | Isolated 9–36 V DC, surge/reverse-polarity protected |
| Comms | USB serial, Wi-Fi (non-approved) | NMEA 2000 / IEC 61162, RS-422/485, Ethernet; FCC/CE |
| Certification | **None** | IEC 60945, IACS UR E10, SOLAS/MED Wheelmark, IEC 62443, UR E26/E27 |
| Analytics | Display patterns, measure periods | Predictive parametric/synchronous-roll warning + PC simulation |

> **Reminder:** This POC is a demonstration device. It is **not marine-certified**, **not waterproof to IP66+**, and must not be relied upon for navigation or safety decisions aboard a vessel.


