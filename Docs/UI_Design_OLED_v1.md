# On-Device UI Design — **Version 1 (128×64 I²C OLED)**

**Status:** Project **V1 / current hardware** (workaround display).
**Display:** 0.96″/1.0″ **SSD1306 128×64 monochrome OLED**, I²C `0x3C`, on the shared bus **SDA=GPIO11 / SCL=GPIO12** (U8g2 hardware I²C).
**Inputs:** EC11 encoder (turn + press `PSH`) on GPIO4/5/6, KEY0 button on GPIO7 — from the old display board.
**Supersedes / superseded by:** This is V1. When the **2.0″ ST7789 TFT** arrives, the colour design in `UI_Design_and_Controls.md` becomes **V2** and replaces this. The **control model and screen map are identical** across V1/V2 — only the rendering (size, colour, fonts) changes, so firmware migration is a `display_ui` swap, not a redesign.

> Panel note: this particular OLED is a **two-zone** part — the **top 16 px are yellow**, the **bottom 48 px blue** (fixed in hardware, not addressable colour). The layout *uses* that: status/clock live in the yellow strip, data lives in the blue area. On a single-colour 128×64 panel the same layout still works (all one colour).

---

## 1. Display & input budget

| Property | Value |
|---|---|
| Resolution | 128 × 64 px, 1 bpp (monochrome) |
| Colour zones | rows 0–15 yellow, rows 16–63 blue (this panel) |
| Library | U8g2, full-buffer (`_F_`), **hardware** I²C `Wire.begin(11,12)` |
| Text budget | ~21 chars × 8 lines at `6x8`; ~10 chars at the big number font |
| Refresh | full-buffer redraw at **10 Hz** (`clearBuffer`→draw→`sendBuffer`) |

Because the screen is tiny and monochrome, **alarm colour is shown by the R/Y/G LEDs + buzzer** (hardware), while the OLED shows the **status word** (inverted/blinking for danger). The COG snake-trail and history stay on the **PC dashboard** (unchanged from the plan).

---

## 2. Control model (unchanged from V2 — learn once)

| Input | Verb | Meaning everywhere |
|---|---|---|
| Encoder **turn** | MOVE / ADJUST | move selection, change value, or cycle the Home secondary line |
| Encoder **press (PSH)** | SELECT / CONFIRM | enter menu, open item, save, capture calibration |
| Encoder **press-hold (~1.5 s)** | CALIBRATE | zero-calibrate shortcut from Home |
| **KEY0** press | BACK / CANCEL | step back; **acknowledge alarm** if one is showing |
| **KEY0** press-hold (~1.5 s) | CONTRAST | cycle OLED contrast Low/Med/High (the mono equiv. of brightness) |

Demo sentence: *“Turn to move, press to choose, KEY0 to go back or acknowledge.”*

---

## 3. Screen map (same four states + alarm overlay)

```
 [BOOT/SELFTEST] --ok--> [HOME] --press--> [SETTINGS] --press(item)--> [EDIT]
                            |  ^ KEY0 back      |  ^ KEY0 back            press=save / KEY0=cancel
                            |  '----------------'
                            '--press-hold--> [CALIBRATE] --press=capture / KEY0=cancel--> HOME
   ALARM overlay: inverted banner over any screen when roll/pitch crosses a threshold;
                  KEY0 / press = acknowledge; auto-clears below (threshold - hysteresis).
```

---

## 4. Boot / self-test screen (rows use yellow header)

Mirrors what you already have on screen, formalised:

```
+----------------------------+ yellow
|MPU:OK  SD:OK   OLED:OK      |
+----------------------------+ blue
|I2C found: 3C 68            |
|Roll/Pitch monitor  v1.0    |
|Calibrating gyro... [####  ]|
|hold still                  |
+----------------------------+
```

- Line 1 (yellow): per-subsystem PASS/FAIL (`MPU`, `SD`, `OLED`). A FAIL shows e.g. `SD:--`.
- Shows I²C scan result (expect `3C 68`), firmware version, and the 2 s gyro-bias capture progress bar.
- Holds ~1.5–2 s, then → Home. A failed subsystem shows a one-line warning but still proceeds (degraded).

---

## 5. Home screen (the only data screen)

```
+----------------------------+ yellow  (rows 0-15)
| NORMAL            12:30:45 |   status word (left) + clock (right)
+----------------------------+ blue   (rows 16-63)
| ROLL    -12.4              |   big number font (~16 px high)
| PITCH    +3.1              |
| T 9.8/7.2s   BAT 88%  SDok |   secondary line (cyclable, 6x8)
+----------------------------+
```

Pixel layout (U8g2 coordinates, y = baseline):

| Element | Font | x, y | Notes |
|---|---|---|---|
| Status word | `6x10` | 2, 12 | `NORMAL` / `WARNING` / `DANGER`; inverted box when WARNING/DANGER |
| Clock | `6x8` | right-aligned, 11 | `HH:MM:SS` from RTC (or `--:--:--` if no RTC) |
| `ROLL` label + value | `profont17`/`logisoso16` (digits) | 2, 34 | sign always shown; ° optional (glyph or "deg") |
| `PITCH` label + value | same | 2, 52 | |
| Secondary line | `6x8` | 2, 63 | **encoder turn cycles** the field set |

**Secondary line cycle (encoder turn on Home):**
1. `T 9.8/7.2s` — roll/pitch **period**
2. `dR -4.1 dP 2.0 /s` — roll/pitch **rates**
3. `BAT 3.92V 88%` — **battery**
4. `SD ok  LOG on` — **SD + logging** state
5. `2026-06-16` — **date**

Sign convention (from concept): pitch **+ = bow up**, roll **+ = starboard**. After **zero-calibration** a level rig reads ~`0.0`.

---

## 5A. Home — **Simple / glance view** (date-time + roll + pitch only)

A stripped-down home that shows **only date, time, roll and pitch** — no status word, no secondary line, no clutter. Good as the default "across-the-cabin glance" screen; the encoder can still flip to the fuller Home (§5) or into Settings.

```
+----------------------------+ yellow  (rows 0-15)
| 2026-06-16      12:30:45   |   date (left) + time (right)
+----------------------------+ blue   (rows 16-63)
|  ROLL      -12.4           |   extra-large digits (no secondary line,
|  PITCH      +3.1           |   so the numbers can be bigger & bolder)
+----------------------------+
```

Pixel layout (U8g2):

| Element | Font | x, y (baseline) | Notes |
|---|---|---|---|
| Date | `6x8` | 2, 11 | `YYYY-MM-DD` (yellow strip) |
| Time | `6x8` | right-aligned, 11 | `HH:MM:SS` from RTC (`--:--:--` if no RTC) |
| `ROLL` + value | `logisoso20`/`profont22` digits | label 4,38 · value right, 40 | bigger than §5 because there's no 3rd line |
| `PITCH` + value | same | label 4,60 · value right, 62 | sign always shown |

Behaviour: identical data source as §5 (fused roll/pitch + RTC). The **alarm overlay and LEDs still work over this screen** — minimal view doesn't mean blind to danger. Encoder **turn** toggles Simple ⟷ full Home (or set Simple as default and reach periods/battery via the full Home's secondary line). Set the preferred default in Settings (`Home style: Simple / Full`).

> This is the cleanest demo face: a bystander instantly reads the date-time and the two angles, exactly like the concept render — while the warning logic runs underneath.

---

## 6. Settings menu (full on-device control)

64 px shows ~**4 rows** of a scrolling list; a `>` cursor marks the selection, value is right-aligned, and a scrollbar pip shows position.

```
+----------------------------+ yellow
| SETTINGS                ^v |
+----------------------------+ blue
|> Roll warn            15 d |
|  Roll danger          25 d |
|  Pitch warn            5 d |
|  Brightness/Contrast  Med  |
+----------------------------+
```
Items (scroll for the rest): Roll warn, Roll danger, Pitch warn, Pitch danger, Contrast, Buzzer (On/Off), Logging (On/Off), Log rate (1/5/10 Hz), Set time, **Zero-calibrate**, **Save & exit**.
Validation: danger auto-kept ≥ warn + 2°. Turn = move, Press = open/run, KEY0 = back.

---

## 7. Edit value

```
+----------------------------+ yellow
| ROLL WARNING               |
+----------------------------+ blue
|                            |
|        15 deg              |   big number font, centred
|   range 5 - 40             |   6x8
|  turn=adjust press=save    |
+----------------------------+
```
Turn = ±1 (fast turn = ±5 acceleration), Press = save → menu, KEY0 = cancel → menu.

---

## 8. Calibrate

```
+----------------------------+ yellow
| ZERO CALIBRATION           |
+----------------------------+ blue
| Place level & still        |
| Pitch +0.1   Roll -0.2     |
|                            |
| press=capture  KEY0=cancel |
+----------------------------+
```
Press captures current attitude as the zero reference (stored in NVS), shows `Saved`, returns to Home. Drives `imu_calibration.cal_zero_now()`.

---

## 9. Alarm overlay (modal, any screen)

Mono screen → use a **full-width inverted banner that blinks**, plus buzzer + LEDs:

```
+----------------------------+
|############################|
|##  DANGER  ROLL 27 deg   ##|   inverted (white fill, black text), ~2 Hz blink
|##  KEY0 = ACKNOWLEDGE     ##|
|############################|
+----------------------------+
```
- WARNING vs DANGER distinguished by text + blink rate (slow vs fast) and by the **Yellow vs Red LED**.
- **KEY0 (or press) = acknowledge** → buzzer stops; banner + LED persist until motion drops below (threshold − hysteresis).
- Banner overlays the centre; the yellow status strip also flips to `WARNING`/`DANGER`.

---

## 10. Status indication on a monochrome screen

| State | OLED | LED | Buzzer |
|---|---|---|---|
| NORMAL | `NORMAL` in yellow strip | Green | off |
| WARNING | `WARNING` inverted, slow blink | Yellow | optional short beeps |
| DANGER | `DANGER` inverted, fast blink + banner | Red | on until ack |
| SENSOR_ERR | `SENSOR ERR` | Red (flicker) | off |

The LEDs carry the colour semantics the mono OLED can't (per MSC.302(87)).

---

## 11. Rendering spec (U8g2)

- Driver: `U8G2_SSD1306_128X64_NONAME_F_HW_I2C u8g2(U8G2_R0, U8X8_PIN_NONE);` then `Wire.begin(11,12); u8g2.setI2CAddress(0x3C<<1); u8g2.begin();` (confirm SSD1306 vs SH1106 from the boot scan — your unit showed SSD1306).
- Full-buffer: each frame `u8g2.clearBuffer(); … draw … u8g2.sendBuffer();` at 10 Hz.
- Fonts: `u8g2_font_6x8_tf` (body), `u8g2_font_6x10_tf` (status), `u8g2_font_logisoso16_tn` or `profont17` (big roll/pitch digits).
- Inversion for alarm: draw filled box `u8g2.drawBox()` then `u8g2.setDrawColor(0)` text, restore.
- Contrast (KEY0-hold): `u8g2.setContrast(low/med/high)`.

---

## 12. Firmware mapping (what changes vs the module plan)

Only the **display layer** changes; everything else (fusion, thresholds, period, logging, alarm logic, config) is identical.

| Module | Change for V1 OLED |
|---|---|
| `display_ui` | Re-implement render for 128×64 U8g2 (this doc). Same state machine, same `input_poll` verbs. |
| `alarm_manager` | Banner = inverted box + blink; colour delegated to LEDs. |
| `configuration_manager` | "Brightness" → **contrast** (0–255). |
| everything else | unchanged. |

---

## 13. V1 → V2 migration (when the 2.0″ TFT arrives)

- Swap `display_ui` implementation back to the **colour 320×240** layout in `UI_Design_and_Controls.md`; keep the same screen-state enum and input handler.
- Re-enable on-device colour status (green/amber/red) and the optional on-device COG plot.
- Move display back to **SPI** (the TFT pins) and free GPIO11/12 if you want — *but note* the OLED freed those by using I²C; on V2 the I²C bus (MPU, RTC) and the TFT SPI must be re-planned (see SDD §9.1). Keep this V1 doc as the historical record.

---

## 14. Assumptions (V1)

- OLED is **SSD1306 128×64** at `0x3C` (confirmed by your boot scan); if it's SH1106, change the U8g2 constructor only.
- Same defaults as the plan: roll 15/25°, pitch 5/8°; 100 Hz sample, 1 Hz log.
- Home is the only data screen; period/rates/battery via the secondary line; COG/history on PC.
- Contrast presets Low/Med/High ≈ 40/128/255.
