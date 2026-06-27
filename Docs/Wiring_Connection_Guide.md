# Wiring & Connection Guide — Roll/Pitch Monitor POC

**Boards connected:** ESP32-S3 dev board · GY-521 (MPU-6050) IMU · **ST7789 2.0″ TFT board with on-board EC11 rotary encoder + KEY0 button** · microSD card reader (SPI, with level shifter)

> **Board identified.** The display is a ST7789 240×320 SPI TFT with an **EC11 rotary encoder** and a **KEY0** push-button mounted on the same PCB (the same module family as the AliExpress listing you sent). The "knob" is therefore a **rotary encoder read by two digital pins (CLK/DT) + a press switch (SW)** — **not** an analog potentiometer. The button and encoder leave through the board's pin header, so they are wired as signals from that header, not as separate parts.

> **Read this first.** GPIO numbers below are a known-good, conflict-free assignment for the ESP32-S3 (avoids the strapping, USB, UART, and flash/PSRAM pins). They are *suggestions* — any free GPIO works as long as the firmware matches. **Always wire to the pin LABELS printed on the board**, not to physical position. A label cross-reference is in §6.

---

## 1. Two buses, one rule

The four peripherals split across **two buses**:

- **I²C** (2 wires, shared) → MPU-6050 only.
- **SPI** (shared clock/data, separate chip-selects) → TFT **and** microSD share `SCK`, `MOSI`, `MISO`; each has its **own CS** pin (see CS caveat in §3.3).
- The **EC11 encoder and KEY0 button live on the TFT board** and come out of its header as digital inputs (encoder = 2 phase pins + optional press; KEY0 = 1 pin).

**Golden rule for shared SPI:** every device must have its own CS, and all CS lines idle **HIGH**. The firmware pulls one CS low at a time. Never tie two CS lines together.

---

## 2. Master pin-assignment table

| ESP32-S3 pin | Net / signal | Goes to | Wire colour (suggested) |
|---|---|---|---|
| **3V3** | +3.3 V rail | MPU-6050 VCC, TFT VCC, knob VCC | Red |
| **5V (VBUS)** | +5 V rail | microSD VCC | Orange |
| **GND** (use ≥2) | Ground | every module GND, button leg, knob GND | Black |
| **GPIO8** | I²C SDA | MPU-6050 SDA | Blue |
| **GPIO9** | I²C SCL | MPU-6050 SCL | Green |
| **GPIO12** | SPI SCK | TFT SCK **+** SD SCK | Yellow |
| **GPIO11** | SPI MOSI | TFT SDA/MOSI **+** SD MOSI | Purple |
| **GPIO13** | SPI MISO | SD MISO (TFT has none) | Grey |
| **GPIO10** | TFT chip-select | TFT CS | White |
| **GPIO17** | TFT data/command | TFT DC (a.k.a. RS) | Cyan |
| **GPIO18** | TFT reset | TFT RES/RST | Indigo |
| **GPIO21** | TFT backlight | TFT BLK/LED | Brown |
| **GPIO14** | SD chip-select | SD CS | Sky |
| **GPIO4** | Encoder phase A | board **CLK** (EC11) | Teal |
| **GPIO5** | Encoder phase B | board **DT** (EC11) | Lime |
| **GPIO6** | Encoder push switch | board **SW** (EC11, optional) | Cyan-2 |
| **GPIO7** | KEY0 button | board **KEY0** | Fuchsia |

Free for future use / not connected: MPU-6050 `INT`, `XCL`, `XDA` (leave open).

> Note the input pins moved vs. the first draft: the encoder needs **two** digital pins (CLK + DT) plus an optional press (SW), and KEY0 is a separate button — four input signals total, all on the TFT board's header.

---

## 3. Per-module connections

### 3.1 GY-521 / MPU-6050 (I²C)

| MPU-6050 pin | Connect to | Note |
|---|---|---|
| VCC | ESP32 **3V3** | GY-521 has an onboard regulator; 3.3 V gives clean 3.3 V logic. |
| GND | ESP32 **GND** | |
| SCL | ESP32 **GPIO9** | I²C clock |
| SDA | ESP32 **GPIO8** | I²C data |
| AD0 | ESP32 **GND** | Sets I²C address **0x68** (AD0→3V3 would make it 0x69). |
| INT | — | Not used in POC. |
| XCL / XDA | — | Auxiliary bus, leave open. |

GY-521 boards include ~2.2 kΩ I²C pull-ups, so **no external pull-ups needed**.

### 3.2 microSD reader (SPI, with level shifter)

| SD module pin | Connect to | Note |
|---|---|---|
| VCC | ESP32 **5V** | The level-shifter/regulator module wants 5 V; it generates 3.3 V for the card internally. |
| GND | ESP32 **GND** | |
| CS / SS | ESP32 **GPIO14** | Its own chip-select. |
| SCK / CLK | ESP32 **GPIO12** | Shared SPI clock. |
| MOSI / DI | ESP32 **GPIO11** | Shared SPI data-out. |
| MISO / DO | ESP32 **GPIO13** | SPI data-in (card → ESP32). |

Format the card **FAT32**. Initialise SD at a lower clock first (e.g., 10–20 MHz) for reliability.

### 3.3 ST7789 2.0″ TFT — display section of the board (SPI, 240×320)

| TFT pin (board label) | Connect to | Note |
|---|---|---|
| VCC | ESP32 **3V3** | 3.3 V logic display. |
| GND | ESP32 **GND** | |
| SCL (= SCK/CLK) | ESP32 **GPIO12** | Shared SPI clock. |
| SDA (= MOSI) | ESP32 **GPIO11** | Shared SPI data-out. |
| RES (= RST) | ESP32 **GPIO18** | Reset. |
| DC (= RS) | ESP32 **GPIO17** | Data/Command select. |
| CS | ESP32 **GPIO10** | Its own chip-select. **See the CS caveat below.** |
| BLK (= LED) | ESP32 **GPIO21** | Backlight (drive HIGH = on; PWM to dim). |

The TFT does **not** use MISO.

> ⚠️ **CS caveat — important for sharing the SPI bus with the SD card.** Most ST7789 boards expose a **CS** pin (8-pin display: VCC GND SCL SDA RES DC CS BLK) → wire it to GPIO10 and the shared bus works fine. **If your board has no CS pin** (7-pin, CS tied low on-board), the display would respond to *all* SPI traffic, including the SD card's — they cannot safely share the bus. In that case, put the **microSD on a second SPI bus**: e.g. `SD_SCK→GPIO36`, `SD_MOSI→GPIO35`, `SD_MISO→GPIO37` *(or any free pins)* and keep `SD_CS→GPIO14`. Check your board for a CS pin first; only fall back to a second bus if it's missing.

### 3.4 EC11 rotary encoder + KEY0 button (both on the TFT board)

These come out of the same board header. The encoder's common pin and the button's far leg are already tied to GND/VCC **on the board**, so you only run the signal pins to the ESP32 — **do not** add separate power/ground for them.

| Board input pin | Connect to | Note |
|---|---|---|
| CLK (encoder A) | ESP32 **GPIO4** | Digital input, `INPUT_PULLUP`; read as quadrature with DT. |
| DT (encoder B) | ESP32 **GPIO5** | Digital input, `INPUT_PULLUP`. |
| SW (encoder push) | ESP32 **GPIO6** | Optional — the press of the knob; `INPUT_PULLUP`, LOW = pressed. |
| KEY0 (button) | ESP32 **GPIO7** | `INPUT_PULLUP`, LOW = pressed. |

How they're used in the POC firmware: **KEY0** = zero/calibrate, **encoder press (SW)** = acknowledge alarm / enter menu, **encoder rotation (CLK/DT)** = adjust thresholds or scroll screens. A 0.1 µF cap from CLK→GND and DT→GND reduces encoder bounce (the spec recommends it). If you don't need on-screen menu adjustment for the demo, you can wire just KEY0 + SW and skip CLK/DT.

---

## 4. ASCII quick-reference

```
                         ESP32-S3 (USB-C powered)
        ┌───────────────────────────────────────────────────┐
        │ 3V3 ──┬──────────────┬───────────────┬──────       │
        │ GND ──┼──┬───────┬───┼──────┬────────┼──┬───       │
   I2C  │ G8 SDA┼─────────────────── MPU-6050 SDA              │
        │ G9 SCL┼─────────────────── MPU-6050 SCL  (AD0→GND)   │
        │       │  │       │   │      │        │  │            │
   SPI  │ G12 SCK├──┴───────┼───┴──────┘ (to TFT SCK + SD SCK) │
        │ G11 MOSI├─────────┼─────────── (to TFT SDA + SD MOSI)│
        │ G13 MISO├─────────────────────────────── SD MISO     │
        │ G10 ─────────────── TFT CS                            │
        │ G17 ─────────────── TFT DC/RS                         │
        │ G18 ─────────────── TFT RES                           │
        │ G21 ─────────────── TFT BLK                           │
        │ G14 ─────────────── SD  CS                            │
        │ G4  ─────────────── ENC CLK ┐  (EC11 encoder,        │
        │ G5  ─────────────── ENC DT  ┘   on the TFT board)    │
        │ G6  ─────────────── ENC SW  (knob press, optional)   │
        │ G7  ─────────────── KEY0 button                       │
        │ 5V  ─────────────── SD VCC                            │
        └───────────────────────────────────────────────────┘
   Power: 3V3 → MPU + TFT board   |   5V → SD module   |   GND → all
   (encoder + KEY0 take power/ground from the TFT board, not separate wires)
```

---

## 5. Power, grounds, and gotchas

- **Power the whole rig from the ESP32-S3's USB-C** (laptop or USB power bank) for the bench demo. USB supplies 5 V / ~500 mA; the board's regulator gives 3.3 V.
- **Estimated draw:** ESP32-S3 (~80–150 mA, more on Wi-Fi) + TFT backlight (~40–60 mA) + SD write peaks (~50–100 mA) + MPU (~4 mA) ≈ **250–350 mA peak** — well within USB limits.
- **Common ground is mandatory** — every module's GND must return to the ESP32 GND. Use at least two of the board's GND pins to avoid daisy-chaining everything through one wire.
- **Don't power the TFT from 5 V** unless its board explicitly has a regulator + level shifters; the bare ST7789 is a 3.3 V part. When unsure, 3.3 V is safe.
- **Keep SPI wires short** (under ~15 cm) and avoid running SCK next to the MPU's I²C lines to reduce noise. Twist or keep GND alongside long runs.
- **Decoupling:** a 100 µF cap across the 5 V→GND near the SD module smooths write-current spikes (prevents resets, Risk R4 in the plan).

---

## 6. Module-label cross-reference

Your silkscreen may differ. Match by **function**, not position:

| Function | Common alternative labels you may see |
|---|---|
| SPI clock | SCK · SCL · CLK · SCLK |
| SPI data → device | SDA · MOSI · DIN · DI |
| SPI data ← device | MISO · DO · SDO (SD only) |
| Data/Command (TFT) | DC · RS · A0 |
| Reset (TFT) | RST · RES |
| Backlight (TFT) | BL · LED · BLK |
| Chip-select | CS · SS |
| I²C data | SDA |
| I²C clock | SCL |

> ⚠️ On an SPI **TFT**, "SDA" means **MOSI** and "SCL/SCK" means the **clock** — it is *not* I²C even though the labels look like it. Only the MPU-6050 is on the I²C bus.

---

## 7. Software configuration (Arduino / ESP-IDF)

**I²C (MPU-6050):**
```cpp
#include <Wire.h>
Wire.begin(8, 9);          // SDA=GPIO8, SCL=GPIO9
// MPU-6050 at address 0x68 (AD0 tied to GND)
```

**Shared SPI bus** — one SPI instance, two CS pins:
```cpp
#define PIN_SCK   12
#define PIN_MOSI  11
#define PIN_MISO  13
#define TFT_CS    10
#define SD_CS     14
SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI);   // shared by TFT + SD
```

**TFT_eSPI `User_Setup.h`** (ST7789 example — adjust driver if your panel differs):
```cpp
#define ST7789_DRIVER
#define TFT_WIDTH  240
#define TFT_HEIGHT 320
#define TFT_MOSI 11
#define TFT_SCLK 12
#define TFT_MISO 13
#define TFT_CS   10
#define TFT_DC   17
#define TFT_RST  18
#define TFT_BL   21
#define TOUCH_CS -1          // touch not used in POC
#define SPI_FREQUENCY 40000000
```

**Inputs (EC11 encoder + KEY0 button — all digital):**
```cpp
pinMode(4, INPUT_PULLUP);    // ENC CLK (phase A)
pinMode(5, INPUT_PULLUP);    // ENC DT  (phase B)
pinMode(6, INPUT_PULLUP);    // ENC SW  (knob press, LOW = pressed)
pinMode(7, INPUT_PULLUP);    // KEY0 button (LOW = pressed)

// Minimal quadrature read (use an encoder library, e.g. ESP32Encoder, for robustness):
int a = digitalRead(4);
if (a != lastA) {                       // edge on CLK
  if (digitalRead(5) != a) counter++;   // DT differs -> one way
  else                      counter--;   // -> the other way
  lastA = a;
}
```
The knob is a **rotary encoder, so there is no `analogRead`** — rotation is counted from the CLK/DT edges, and the press is a digital pin.

> If the display shows nothing, the most common fixes are: wrong driver (try `ST7735_DRIVER` or `ILI9341_DRIVER`), `TFT_RST` not connected, or backlight pin not driven HIGH. If colours are inverted, add `tft.invertDisplay(true);`.

---

## 8. Bring-up checklist (do in this order)

1. **Power only** — connect USB, confirm the ESP32-S3 enumerates and 3V3/5V rails read correctly with a multimeter.
2. **I²C scan** — run an I²C scanner sketch; you must see **0x68** (MPU-6050). If absent, check SDA/SCL not swapped and AD0→GND.
3. **IMU read** — print raw accel/gyro; tilt the board and watch values change sign.
4. **TFT** — run a TFT_eSPI test; if blank, work through the §7 note.
5. **SD** — `SD.begin(14)`; list files / write a test line. If it fails, lower SPI clock and confirm 5 V on the module.
6. **Both SPI devices together** — confirm TFT still draws *and* SD still writes (proves CS isolation works).
7. **Inputs** — KEY0 and ENC-SW read LOW on press; rotating the knob increments/decrements the counter (swap CLK/DT if it counts backwards).
8. Only then layer on the firmware modules from the implementation plan.

---

*Pins chosen avoid ESP32-S3 strapping pins (0, 3, 45, 46), USB (19, 20), UART0 (43, 44), and flash/PSRAM (26–37). The second-SPI-bus fallback in §3.3 uses 35/36/37 — only valid on S3 modules **without** octal PSRAM; if yours has octal PSRAM, pick other free pins. Any free GPIO may be substituted as long as the firmware constants match.*
