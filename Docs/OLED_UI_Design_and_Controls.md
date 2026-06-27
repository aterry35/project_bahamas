# Temporary OLED UI & Control Mapping - Roll/Pitch Monitor POC

**Display:** 128x64 I2C OLED, SSD1306 / SH1106 / SSD1309 class, monochrome.
**Current role:** temporary working display for firmware bring-up until the new 2 inch TFT arrives.
**Inputs:** EC11 rotary encoder with push switch, plus KEY0 button.
**Main rule:** keep the interaction model compatible with the later 2 inch UI, but simplify the visual layout for the OLED.

This document replaces the old TFT-first UI only for the current OLED build. The old `UI_Design_and_Controls.md` remains useful as the target design for the larger display.

---

## 1. Current Hardware Assumptions

| Function | Current working connection | Notes |
|---|---:|---|
| OLED SDA | GPIO11 | Shared I2C bus |
| OLED SCL | GPIO12 | Shared I2C bus |
| OLED address | 0x3C | Validated on bench |
| MPU-6050 address | 0x68 | Same I2C bus |
| Encoder A | GPIO4 | Input pull-up |
| Encoder B | GPIO5 | Input pull-up |
| Encoder press | GPIO6 | Active-low |
| KEY0 | GPIO7 | Active-low |
| SD CS | GPIO10 | SPI chip select |
| SD SCK | GPIO13 | SPI clock |
| SD MOSI | GPIO14 | SPI MOSI / DI |
| SD MISO | GPIO15 | SPI MISO / DO |

The OLED has no color and no real backlight control. Alarm color must therefore come from the external green/yellow/red LEDs, buzzer, and text status on the OLED.

---

## 2. OLED Design Constraints

| Constraint | Design decision |
|---|---|
| 128x64 pixels only | Simple instrument Home screen plus separate compact data pages |
| Monochrome | Use text labels, inverse video, blink, and external LEDs for status |
| Small text | Use short labels: `R`, `P`, `SD`, `IMU`, `LOG`, `WARN`, `DANG` |
| No color status bar | Alarm/status overlays show status text; LEDs provide color |
| Limited graph space | Use mini bars only; COG snake/trail stays on PC dashboard |
| No backlight dimming | Replace brightness setting with OLED contrast / sleep option if needed |
| I2C display sharing bus with IMU | Display refresh must not block sensor reads; target 5-10 Hz UI refresh |

---

## 3. Control Model

The physical controls should behave the same now and later on the 2 inch display.

| Input | Verb | Meaning everywhere |
|---|---|---|
| Encoder turn | MOVE / ADJUST | Change page from Home/Data, move menu selection, or change an edit value |
| Encoder press | SELECT / CONFIRM | Open menu, select item, save edit, capture calibration |
| Encoder press hold, about 1.5 s | CALIBRATE | Shortcut to zero-calibration from Home |
| KEY0 press | BACK / CANCEL / ACK | Back one screen, cancel edit, or acknowledge alarm |
| KEY0 hold, about 1.5 s | OLED MODE | Cycle contrast mode or OLED on/off timeout |

Demo sentence: "Turn to change page, press to select, KEY0 to go back or acknowledge."

---

## 4. Screen Map

The OLED build uses fewer screens than the TFT design. It should not attempt full graphical pages. The Home screen is reserved for only live roll, live pitch, time, and date.

```text
 boot
  |
  v
+----------------+
| SELF-TEST      |
+----------------+
  |
  v
+----------------+    turn         +----------------+
| HOME           | <-------------> | DATA PAGE      |
| roll/pitch/time|                 | cumulative     |
+----------------+                 +----------------+
  | press SW                         | press SW
  v                                  v
+---------------------------------------------+
| MENU                                        |
| compact list                                |
+---------------------------------------------+
  | press item                    | Zero calibrate
  v                               v
+----------------+             +----------------+
| EDIT VALUE     |             | ZERO CAL       |
| adjust/save    |             | capture level  |
+----------------+             +----------------+

KEY0 returns toward Home. Holding encoder press from Home opens ZERO CAL directly.

Alarm banner can appear over HOME, DATA PAGE, MENU, EDIT, or ZERO CAL.
```

---

## 5. Startup Self-Test Screen

Shown for about 1.5 to 2 seconds at boot, then automatically enters Home.

```text
ROLL MONITOR POC
IMU:OK  OLED:OK
SD:OK   RTC:--
I2C:3C 68
LOG:/2026-06-16
```

Behavior:

- If a required device fails, keep booting into Home but show the fault through a temporary status overlay and on the Cumulative Data page.
- If SD fails, continue live display and serial output; logging status becomes `SDERR`.
- If IMU fails, show `IMU ERR` and keep retrying in the background.
- RTC is optional during early POC; if missing, use USB/compile/startup time and mark `RTC:--`.

---

## 6. Home Screen

Home is the main demo screen. It must be readable at arm's length and should show only the core instrument values: roll, pitch, time, and date. Status, period, SD, event counts, and diagnostic values belong on separate pages.

### 6.1 Normal Home Layout

```text
12:30:45
2026-06-16

ROLL   +02.4 deg
PITCH  -01.1 deg
```

Line usage:

| Line | Content | Notes |
|---:|---|---|
| 1 | Time | `HH:MM:SS` from RTC/time manager |
| 2 | Date | `YYYY-MM-DD` |
| 3 | Blank spacer | Keeps the screen readable |
| 4 | Roll angle | Roll sign convention: positive = starboard |
| 5 | Pitch angle | Pitch sign convention: positive = bow up |

Rules:

- Do not show SD status, IMU status, event counts, rates, period, or debug data on the normal Home screen.
- Normal/warning/danger color state should be shown by external LEDs.
- If a warning or danger is active, the alarm overlay may temporarily replace the clean Home layout.
- Encoder turn from Home opens the Cumulative Data page.
- Encoder press from Home opens the Menu.
- Encoder hold from Home opens Zero Calibration.

### 6.2 Optional Compact Bar Variant

If numeric-only Home feels too plain during bench testing, use tiny bars only when they do not crowd the date/time.

Use fixed-width text bars so the layout works on any U8g2 5x7 or 6x10 font.

```text
|---*---| near level
|-----*-| positive angle
|-*-----| negative angle
|------!| above warning/danger threshold
```

The bar is glanceable only. The numeric value is authoritative.

---

## 7. Cumulative Data Page

The Cumulative Data page holds information that is useful but not needed on the main Home screen.

```text
DATA TODAY
MaxR +12.4 MaxP -04.1
T R09.8 P07.2
EV W03 D00
LOG 1Hz SDOK
K Home  SW Menu
```

Suggested fields:

| Field | OLED text example | Source |
|---|---|---|
| Today's max roll/pitch | `MaxR +12.4 MaxP -04.1` | daily summary accumulator |
| Period | `T R09.8 P07.2` | `period_calculation` |
| Event counts | `EV W03 D00` | `threshold_detector` / event logger |
| SD/log state | `LOG 1Hz SDOK` | `sd_card_logger` |
| Battery later | `BAT 4.02V 78%` | Battery ADC when added |
| Sensor health | `IMU OK RTC --` | self-test/status flags |

Rules:

- Encoder turn cycles between Home and this page.
- KEY0 returns to Home.
- Encoder press opens Menu.
- Do not put the COG trail here; keep COG trail on the PC/serial/Wi-Fi dashboard until the larger display arrives.

---

## 8. Alarm Display

Because the OLED is monochrome, alarm severity must be duplicated in three places:

1. OLED top-line status text.
2. External green/yellow/red LEDs.
3. Buzzer for unacknowledged warning/danger if enabled.

### 8.1 Warning Example

```text
WARN ROLL +16.2
R +16.2  |-----!-|
P -01.1  |--*----|
KEY0 ACK BUZ
SDOK LOG 1Hz
```

### 8.2 Danger Example

```text
DANG ROLL +26.8
*** DANGER ***
R +26.8 deg
P -02.0 deg
KEY0 ACK
LOGGING EVENT
```

Rules:

- Warning status text may blink slowly, about 1 Hz.
- Danger screen may invert the first two lines or blink faster, about 2 Hz.
- KEY0 press acknowledges the buzzer only.
- Visual status stays active until roll/pitch returns below threshold minus hysteresis.
- Event logging starts when the threshold is crossed, not when the user acknowledges.

---

## 9. Menu Screen

The OLED cannot show a full settings table. Show two or three rows at a time with a cursor.

```text
MENU
> Roll warn 15
  Roll dang 25
  Pitch warn 5
SW select  K back
```

Menu order:

1. Roll warning
2. Roll danger
3. Pitch warning
4. Pitch danger
5. Log rate
6. Logging on/off
7. Buzzer on/off
8. OLED contrast
9. Zero calibrate
10. SD status
11. Set time, if RTC installed
12. Save and exit

Values should use the same validation rules as the TFT design:

| Setting | Range / options | Default |
|---|---:|---:|
| Roll warning | 5 to 40 deg | 15 deg |
| Roll danger | warning + 2 to 45 deg | 25 deg |
| Pitch warning | 2 to 20 deg | 5 deg |
| Pitch danger | warning + 2 to 25 deg | 8 deg |
| Log rate | 1 / 5 / 10 Hz | 1 Hz |
| Logging | On / Off | On |
| Buzzer | On / Off | On |
| OLED contrast | Low / Med / High | High |

---

## 10. Edit Screen

Use a dedicated edit screen instead of inline editing.

```text
EDIT ROLL WARN

Value: 15 deg

Turn adjust
SW save  K cancel
```

Rules:

- Encoder turn changes the value.
- Fast turn may step by 5 deg for thresholds.
- Encoder press saves and returns to Menu.
- KEY0 cancels and returns to Menu.
- Invalid values are clamped immediately.
- Changes are saved to NVS and optionally mirrored to `/config.json` after Save and exit.

---

## 11. Zero Calibration Screen

```text
ZERO CAL
Place unit level
and keep still

R +0.3 P -0.2
SW set  K cancel
```

Rules:

- Encoder press captures the current attitude as zero reference.
- Store calibration in NVS.
- Show `SAVED` for about 1 second, then return Home.
- KEY0 cancels without changing calibration.
- If motion is too high during capture, show `KEEP STILL` and do not save.

Suggested stillness gate:

| Check | Pass target |
|---|---:|
| Roll rate | less than 1.0 deg/s |
| Pitch rate | less than 1.0 deg/s |
| Accel magnitude | 0.95 g to 1.05 g |
| Stable time | 1 second |

---

## 12. SD Status Screen

This screen helps bench debugging without opening Serial Monitor.

```text
SD STATUS
Type: SDHC
Size: 29818MB
W:OK R:OK
S13 M14 D15 C10
K retest
```

Use this during development and keep it in the POC firmware. It is useful for customer demos because it proves data is being stored.

---

## 13. Display Refresh Rules

| Item | Target |
|---|---:|
| IMU sampling | 50 to 100 Hz minimum |
| OLED refresh | 5 to 10 Hz |
| Input scan | 100 to 200 Hz |
| SD write | 1 Hz default continuous log |
| Alarm status update | 10 Hz |

Implementation rules:

- Do not clear and redraw more often than needed.
- Do not block sensor sampling while writing the OLED.
- Keep the OLED update function short; no long I2C scans in normal UI loop.
- Run full I2C scan only on boot or debug command.
- If OLED update fails, keep logging and alarms alive.

---

## 14. Firmware Mapping

| OLED UI feature | Firmware module |
|---|---|
| Home drawing, page switching, optional compact bars | `display_ui` |
| Cumulative Data page | `display_ui` + daily/event accumulators |
| Encoder and KEY0 events | `input_driver` or `display_ui` input handler |
| Settings/edit state machine | `configuration_manager` + `display_ui` |
| Zero calibration screen | `imu_calibration` |
| Warning/danger banners | `threshold_detector` + `alarm_manager` |
| LEDs and buzzer | `alarm_manager` |
| SD status screen | `sd_card_logger` |
| Time/date display | `rtc_time_manager` |
| Period line | `period_calculation` |
| Serial/PC graph output | `serial_streamer` or `wifi_dashboard` |

---

## 15. Migration Path to the New 2 Inch Display

Keep UI logic separate from rendering so the firmware can move back to the larger display without rewriting behavior.

| Keep common | OLED renderer now | 2 inch renderer later |
|---|---|---|
| UI state enum | Text-only layouts | Color panels and larger typography |
| Input event model | Same encoder/KEY0 verbs | Same encoder/KEY0 verbs |
| Config model | Compact menu | Full settings list |
| Alarm state | Text + blink + LEDs | Color banner + LEDs |
| Calibration flow | Text screen | Larger guided screen |
| Data model | Same `UiSnapshot` struct | Same `UiSnapshot` struct |

Recommended code shape:

```text
display_ui/
  ui_state.h          shared state machine and input verbs
  ui_model.h          roll/pitch/status/config snapshot structs
  oled_renderer.*     current 128x64 implementation
  tft_renderer.*      later 2 inch implementation
```

Do not put threshold logic, SD logging, or calibration math inside the renderer. The renderer should only display the latest state and emit input events.

---

## 16. Assumptions To Confirm

- OLED remains a temporary bring-up display only.
- Home screen shows only roll, pitch, time, and date during normal operation.
- Cumulative values live on a separate OLED page.
- COG trail is PC/serial/Wi-Fi dashboard only during OLED phase.
- On-device OLED settings are enough for demo threshold changes.
- RTC may be added later; current UI must tolerate RTC missing.
- Battery voltage display waits until battery ADC hardware is connected.
- External LEDs provide the real green/yellow/red indication.
- New 2 inch display will restore richer graphics, color alarm bars, and possible on-device COG view.
