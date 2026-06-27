# On-Device UI & Control Mapping — Roll/Pitch Monitor POC

**Display:** ST7789 2.0″ TFT, 240×320, used in **landscape (320×240)**.
**Inputs:** EC11 rotary encoder (turn + press SW) and KEY0 button — both on the TFT board.
**Decisions locked:** full on-device control; **Home is the only data screen** on the device; the COG snake-trail, period history and day-summary live on the **PC/Wi-Fi dashboard**, not the small screen.

---

## 1. The control model (learn it once, works everywhere)

Three physical inputs give five actions. Each input keeps the **same verb** on every screen, so the device is learnable in seconds — important for a non-technical bridge user and for a clean demo.

| Input | Verb | Meaning everywhere |
|---|---|---|
| **Encoder — turn** | **MOVE / ADJUST** | Move a selection, or change the value being edited. |
| **Encoder — press (SW)** | **SELECT / CONFIRM** | Enter the menu, open an item, save an edit, capture calibration. |
| **Encoder — press & hold (≈1.5 s)** | **CALIBRATE** | Shortcut to zero-calibration from Home. |
| **KEY0 — press** | **BACK / CANCEL** | Step back one level. **If an alarm is showing, KEY0 = ACKNOWLEDGE** (silences the buzzer). |
| **KEY0 — press & hold (≈1.5 s)** | **BRIGHTNESS** | Cycle backlight Day → Dim → Night (bridge night-vision friendly). |

> One sentence for the demo: **“Turn to move, press to choose, KEY0 to go back or acknowledge an alarm.”**

---

## 2. Screen map

Only four on-device states, plus a modal alarm overlay that can appear over any of them.

```
        ┌────────────┐  press (SW)        ┌───────────────┐  press on item   ┌────────────┐
 boot → │   HOME      │ ─────────────────► │  SETTINGS menu │ ───────────────► │ EDIT value  │
 self-  │ (live data) │ ◄───────────────── │  (scroll list) │ ◄─────────────── │ (adjust)    │
 test   └────┬───────┘   KEY0 (back)       └──────┬────────┘   press=save /     └────────────┘
             │                                    │            KEY0=cancel
             │ press-hold (SW)  OR  Settings▸Zero-calibrate
             ▼
       ┌──────────────┐  press = capture zero
       │ CALIBRATE     │  KEY0  = cancel
       │ (level & set) │ ──────────► back to HOME
       └──────────────┘

   ⚠ ALARM OVERLAY  — drawn on top of whatever screen is active when roll/pitch
                      crosses a threshold. KEY0 (or SW) = acknowledge. Auto-clears
                      when motion returns below threshold (with hysteresis).
```

---

## 3. Per-screen control mapping

| Screen | Encoder turn | Encoder press (SW) | Encoder hold | KEY0 press | KEY0 hold |
|---|---|---|---|---|---|
| **Home** | Cycle the secondary readout (Period → Rates → Battery → SD/Log → Date) | Open **Settings** | Start **Zero-calibration** | Acknowledge alarm *(if active)* — otherwise no-op | Brightness Day/Dim/Night |
| **Settings menu** | Move highlight up/down (wraps) | Open highlighted item → **Edit**, or run action (Calibrate, Save&Exit) | — | **Back** to Home | Brightness |
| **Edit value** | Decrease / increase value (fast turn = bigger steps) | **Save** & return to menu | — | **Cancel** (discard) & return | Brightness |
| **Calibrate** | — | **Capture** zero reference → Home | — | **Cancel** → Home | Brightness |
| **Alarm overlay** *(modal)* | (passes through to screen below) | Acknowledge | — | **Acknowledge** (silence buzzer; banner stays until cleared) | Brightness |

Notes: the encoder’s **turn on Home** is what replaces the period/rates/summary screens you didn’t want as separate pages — you still reach that data by rotating through the one-line secondary field. Fast-turn acceleration in Edit makes 5→40° quick without many clicks.

---

## 4. Home screen layout (320 × 240, landscape)

```
┌──────────────────────────────────────────────────────────┐  ← STATUS BAR (color = state)
│ ● NORMAL                                   12:30:45  ▣ ▮  │     green / amber / red
├───────────────────────────┬──────────────────────────────┤
│ PITCH                      │ ROLL                          │
│   +2.3°                    │   −1.6°                       │  ← big glanceable numbers
│  ─30 ──┼──●──┼── +30       │  ─30 ──┼─●───┼── +30          │  ← scale bar + live marker
├───────────────────────────┴──────────────────────────────┤
│ Roll T 9.8s     Pitch T 7.2s        (◀ turn to change ▶)  │  ← SECONDARY (cyclable)
├──────────────────────────────────────────────────────────┤
│ Turn: info    Press: menu    KEY0: brightness             │  ← control hint (dims after 5s)
└──────────────────────────────────────────────────────────┘
```

Layout regions:

- **Status bar (top, ~28 px):** background color *is* the alarm state — green `NORMAL`, amber `WARNING`, red `DANGER` — so state is readable across the room. Right side shows clock + small SD (`▣`) and battery (`▮`) icons.
- **Twin readouts (middle):** `PITCH` and `ROLL` each with a large signed value (≥30 px font) and a −30…+30° scale with a moving marker. Sign convention from the concept image: pitch **+ = bow up**, roll **+ = starboard**.
- **Secondary line (cyclable):** rotate the encoder to step through `Roll/Pitch period` → `roll/pitch rate (°/s)` → `battery V / %` → `SD + logging state` → `date`. One line, no extra screens.
- **Control hint (bottom):** fades after 5 s of no input to reduce clutter; reappears on any input.

Color tokens follow IMO MSC.302(87) semantics (red danger / amber warning / green normal) so the demo aligns with the design-doc’s bridge-alert guidance.

---

## 5. Settings menu (full on-device control)

Scrollable list; each row shows label + current value. Values validate live.

| Item | Range / options | Default | Validation |
|---|---|---|---|
| Roll warning | 5 – 40° | 15° | must be < Roll danger |
| Roll danger | (warn+2) – 45° | 25° | kept ≥ warning + 2° |
| Pitch warning | 2 – 20° | 5° | must be < Pitch danger |
| Pitch danger | (warn+2) – 25° | 8° | kept ≥ warning + 2° |
| Backlight | 10 – 100 % | 80 % | — |
| Buzzer | On / Off | On | — |
| Logging | On / Off | On | writes `sd_status` when off |
| Log rate | 1 / 5 / 10 Hz | 1 Hz | row-write rate (sampling stays 100 Hz) |
| Set time | HH:MM | — | writes DS3231 |
| **Zero-calibrate** | action | — | opens Calibrate screen |
| **Save & exit** | action | — | persists to NVS + `config.json` |

Edits are held in RAM and committed by **Save & exit** (or auto-saved on each confirm — configurable). This is the on-device counterpart to `configuration_manager` in the firmware plan; the same values live in `/config.json` on the SD card.

---

## 6. Calibration screen

```
        ZERO CALIBRATION
   Place the unit level and still.
        Pitch  +0.1°   Roll  −0.2°
   ──────────────────────────────
     Press = capture     KEY0 = cancel
```

Press (SW) captures the current attitude as the zero reference, stores it (NVS), shows “Saved ✓”, and returns to Home. This drives `imu_calibration.cal_zero_now()`. A startup **self-test** screen (IMU id, gravity ≈1 g, RTC ticking, SD writable) flashes for ~1.5 s at boot before Home.

---

## 7. Alarm overlay (modal, any screen)

When `threshold_detector` reports WARNING or DANGER, `alarm_manager` draws a banner over the active screen and sounds the buzzer (if enabled):

```
   ┌──────────────────────────────────────┐
   │  ⚠  DANGER — ROLL 27°                 │   ← red (danger) / amber (warning), blinking
   │      KEY0 = acknowledge               │
   └──────────────────────────────────────┘
```

- **KEY0 (or SW) = acknowledge** → silences the buzzer; the banner and red LED persist until motion drops below threshold − hysteresis.
- The on-board R/Y/G LEDs mirror the state regardless of which screen is showing.
- Warnings use amber, danger uses red, blinking duty-cycle continues until acknowledged — per MSC.302(87).

---

## 8. How this maps to the firmware modules

| UI element | Firmware module (from the plan) |
|---|---|
| Drawing all screens, secondary cycling, hint fade | `display_ui` |
| Reading turn/press/hold + KEY0 short/long, debouncing | `display_ui` input handler (+ `ESP32Encoder`) |
| Settings values, ranges, persistence | `configuration_manager` (NVS + `config.json`) |
| Banner, buzzer, LED colors, acknowledge | `alarm_manager` |
| Zero-capture + self-test screen | `imu_calibration` |
| Clock on status bar, “Set time” | `rtc_time_manager` |
| SD/battery icons, logging on/off state | `sd_card_logger` + battery ADC |

---

## 9. Assumptions (per your choices — confirm if any differ)

- On the device: **Home + Settings/Edit + Calibrate + alarm overlay** only. **No** on-device COG, period, or summary *pages* — period/rates/battery are reachable via the Home secondary line; the COG snake-trail and history are on the **PC dashboard**.
- Long-press threshold ≈1.5 s; encoder detents = 20 PPR (EC11). Fast-turn acceleration in Edit.
- Day/Dim/Night backlight presets ≈ 100 / 50 / 15 %.
- Defaults above match the implementation-plan assumptions (roll 15/25°, pitch 5/8°). Change anytime in Settings.
