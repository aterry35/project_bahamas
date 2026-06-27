# Software Design Document (SDD)
## Shipboard Roll & Pitch Monitor — Proof of Concept (Firmware V1)

| Field | Value |
|---|---|
| Document | Software Design Document (SDD) |
| Product | Shipboard Roll/Pitch Monitor — POC |
| Firmware version | 1.0 (POC) |
| Target | ESP32-S3 (Arduino-ESP32 / ESP-IDF) |
| Document version | 1.0 |
| Date | 13 June 2026 |
| Status | For review |
| Author | Embedded systems / firmware architecture |

> **Scope guard.** This firmware **measures, displays, logs, and reports** pitch and roll. It generates **no** control output to any ship system (stabilizers, ballast, fins, lashing, motors). It is **not** marine-certified. All such items are out of scope for V1.

---

## 0. Table of contents

1. Introduction
2. References
3. System overview & context
4. Design constraints, assumptions, dependencies
5. Architectural design
6. Runtime / process & timing model
7. Data design
8. Detailed module design (14 modules)
9. Interface design (HW, file, comms, UI)
10. State machines
11. Algorithms
12. Error handling, fault tolerance & watchdog
13. Resource budget (memory, CPU, power)
14. Build, configuration & coding standards
15. Verification mapping
16. Requirements traceability matrix
17. Risks & open items
18. Appendices (pin map, CSV schemas, sequence diagrams)

---

## 1. Introduction

### 1.1 Purpose
This SDD specifies the complete software design of the POC firmware so that implementation can proceed unambiguously and be verified against the requirements. It defines the architecture, runtime model, data structures, module interfaces (the contracts that become the C/C++ headers), algorithms, state machines, and resource budgets.

### 1.2 Scope
The firmware runs on a single ESP32-S3 board and drives: a MEMS IMU (roll/pitch), an ST7789 TFT with an EC11 encoder + KEY0 button (UI), a DS3231 RTC (time), a microSD card (logging), status LEDs + buzzer (alarm), and optional Wi-Fi/USB-serial streaming for a PC dashboard. It implements calibration, threshold detection, oscillation-period measurement, CSV logging (continuous, event, daily summary), and a local UI.

### 1.3 Intended audience
Firmware engineer(s) implementing V1; the reviewer/architect; and the test engineer mapping the test plan.

### 1.4 Definitions & acronyms

| Term | Meaning |
|---|---|
| POC | Proof of Concept |
| IMU | Inertial Measurement Unit (accel + gyro) |
| Roll | Rotation about the vessel's longitudinal axis (+ = starboard) |
| Pitch | Rotation about the transverse axis (+ = bow up) |
| Period | Time of one full oscillation of roll or pitch |
| COG (proxy) | Roll-vs-pitch tilt vector visualised as a moving point (not true centre of gravity) |
| NVS | Non-Volatile Storage (ESP32 key/value flash) |
| ISR | Interrupt Service Routine |
| Complementary filter | Gyro+accel fusion producing drift-stable angles |
| RTOS | FreeRTOS (bundled with ESP32 Arduino/IDF) |

---

## 2. References

| Ref | Document |
|---|---|
| R1 | POC Implementation Plan — `POC_Implementation_Plan_Roll_Monitor.md` (firmware module list, CSV schemas, risks, test plan) |
| R2 | Wiring & Connection Guide — `Wiring_Connection_Guide.md` (pin map, buses, CS caveat) |
| R3 | On-Device UI & Control Mapping — `UI_Design_and_Controls.md` (screens, control verbs, state map) |
| R4 | Project brief — "Shipboard Roll-Monitoring and Early-Warning Sensor" design report (customer requirements 1–15) |
| R5 | ESP32-S3 Technical Reference Manual & Arduino-ESP32 core docs |
| R6 | Datasheets: MPU-6050, DS3231, ST7789, EC11, TP4056 |
| R7 | IMO MSC.302(87) Bridge Alert Management (alarm colour/priority semantics, informative) |

---

## 3. System overview & context

### 3.1 Context diagram

```
            ┌──────────────────────── ESP32-S3 firmware ───────────────────────┐
  physical  │                                                                   │
  motion ─► │  IMU(I²C) ─► fusion ─► angles ─► thresholds ─► alarm ─► LEDs/buzzer│─► crew (visual/audible)
            │                         │  └─► period                              │
   RTC(I²C)─┤                         ├─► display_ui ──────────────────────────► │─► TFT + encoder/KEY0 (crew)
            │                         └─► sd_logger ─► CSV files ────────────────┤─► microSD card (offline analysis)
            │                              ▲                                     │
            │  config (NVS + /config.json) ┘     wifi/serial ───────────────────│─► PC dashboard (COG, history)
            │  watchdog/error_handler (cross-cutting)                            │
   power ──►│  battery ADC ─► summary                                           │
            └───────────────────────────────────────────────────────────────────┘
```

### 3.2 Operating modes
- **Boot/Self-test:** verify devices, load config & calibration, show splash.
- **Run (normal):** sample → fuse → evaluate → display/log at scheduled rates.
- **Run (alarm):** as normal, plus banner/LED/buzzer; awaiting acknowledge.
- **Config/UI:** user in Settings/Edit/Calibrate; sampling & logging continue.
- **Degraded:** a non-fatal fault (no SD, no RTC, sensor dropout) flagged but device keeps measuring/displaying.
- **Safe/Fault:** watchdog reboot on hang; fault cause persisted.

---

## 4. Design constraints, assumptions, dependencies

### 4.1 Constraints
- Single MCU, battery/USB powered; no control outputs (hard constraint).
- 3.3 V logic; shared SPI for TFT + SD; single I²C bus for IMU + RTC.
- Commercial-grade parts (0–70 °C); demo environment only.

### 4.2 Assumptions (inherited from R1/R3; configurable)

| ID | Assumption |
|---|---|
| A-SAMP | IMU sampled & fused at **100 Hz** |
| A-DISP | Display refresh **10 Hz** |
| A-LOG | Continuous log row write **1 Hz** (configurable 1/5/10 Hz) |
| A-THR | Defaults: roll 15°/25°, pitch 5°/8° (warning/danger) |
| A-ACC | Target **±0.5–1° dynamic** (MPU-6050); ±0.1° is a final-product spec, out of scope |
| A-UI | Home is the only on-device data screen; COG/history on PC dashboard |

### 4.3 Software dependencies (libraries)

| Library | Use | Pinned |
|---|---|---|
| Arduino-ESP32 core | Wire, SPI, FreeRTOS, NVS (Preferences), WiFi | ≥ 3.0.x |
| `MPU6050` (or `I2Cdevlib`) / `Adafruit_MPU6050` | IMU driver | per build |
| `RTClib` (Adafruit) | DS3231 | per build |
| `TFT_eSPI` (Bodmer) | ST7789 display | per build |
| `ESP32Encoder` | EC11 quadrature | per build |
| `SD` / `SdFat` | FAT32 SD logging | per build |
| `ArduinoJson` | `/config.json` parse/write | per build |
| `ESPAsyncWebServer` + `AsyncTCP` (optional) | Wi-Fi dashboard | per build |

Exact versions are frozen in `platformio.ini` (§14).

---

## 5. Architectural design

### 5.1 Architectural style
Layered + module (component) architecture on a **FreeRTOS two-task** runtime. Drivers isolate hardware; application modules are hardware-independent and unit-testable on host where practical. Cross-cutting concerns (config, time, error/watchdog) are shared services.

### 5.2 Layers

```
┌──────────────────────────────────────────────────────────────┐
│ L4  Application / orchestration   main.cpp scheduler           │
├──────────────────────────────────────────────────────────────┤
│ L3  Domain modules                                             │
│   sensor_fusion_filter · pitch_roll_calculation ·              │
│   threshold_detector · period_calculation ·                    │
│   daily_report_generator · display_ui · alarm_manager ·        │
│   wifi_dashboard / serial_streamer                             │
├──────────────────────────────────────────────────────────────┤
│ L2  Services (cross-cutting)                                   │
│   configuration_manager · rtc_time_manager ·                   │
│   imu_calibration · sd_card_logger · error_handler/watchdog    │
├──────────────────────────────────────────────────────────────┤
│ L1  Drivers (hardware)                                          │
│   sensor_driver(IMU) · rtc_driver · sd_driver ·                │
│   display_driver(TFT) · input_driver(encoder/KEY0) ·           │
│   gpio/led/buzzer · adc(battery)                               │
├──────────────────────────────────────────────────────────────┤
│ L0  Platform   Arduino-ESP32 / ESP-IDF, FreeRTOS, HAL          │
└──────────────────────────────────────────────────────────────┘
```

Rule: a layer may call only the layer below it and L2 services. No driver calls a domain module (no upward calls); domain modules never touch hardware registers directly.

### 5.3 Module dependency graph (compile/call direction)

```
sensor_driver ─► imu_calibration ─► sensor_fusion_filter ─► pitch_roll_calculation
                                                                 │
        ┌────────────────────────────────────────────────────────┼───────────────┐
        ▼                         ▼                                ▼               ▼
 threshold_detector        period_calculation               display_ui      wifi/serial
        │                                                        ▲
        ▼                                                        │
 alarm_manager ──► led/buzzer drivers                      input_driver
        │
        ▼
 sd_card_logger ◄── rtc_time_manager      daily_report_generator ─► sd_card_logger
        ▲
        └── configuration_manager (read by all)     error_handler/watchdog (monitors all)
```

### 5.4 Deployment to cores

| Core | Task | Responsibility |
|---|---|---|
| **Core 1 (APP)** | `task_realtime` | Sampling, fusion, angles, thresholds, period, alarm, logging, display — the deterministic loop. |
| **Core 0 (PRO)** | `task_comms` | Wi-Fi/web server + serial streaming (bursty, non-deterministic) so it never stalls the real-time loop (Risk R4). |
| both | FreeRTOS idle + WDT | Per-task watchdog feeding. |

Inter-task data passes through a single mutex-protected `SharedState` snapshot (latest angles/status/period) — comms reads, realtime writes (§7.5).

---

## 6. Runtime / process & timing model

### 6.1 Scheduler
`task_realtime` runs a fixed-tick cooperative scheduler at a 1 ms base using `vTaskDelayUntil`, dispatching sub-rates by counter. No blocking calls in the loop (SD writes are bounded and flushed; long ops deferred).

### 6.2 Rate table

| Activity | Rate | Period | Notes |
|---|---|---|---|
| IMU read + fusion + angles | 100 Hz | 10 ms | Hard real-time; jitter budget < 2 ms |
| Threshold + period update | 100 Hz | 10 ms | Same tick as angles |
| Display render | 10 Hz | 100 ms | Partial redraws only |
| Input scan (encoder/KEY0) | 200 Hz | 5 ms | Encoder via ISR + 5 ms debounce poll |
| Continuous log row | 1 Hz (cfg 1/5/10) | 1000 ms | Buffered, flush each row |
| Battery ADC sample | 1 Hz | 1000 ms | Averaged |
| Daily summary | on date rollover | — | + 60 s NVS checkpoint |
| WDT feed (each task) | 2 Hz min | ≤ 500 ms | Hardware task WDT |
| Wi-Fi / serial push | 5–10 Hz | core 0 | Independent of realtime |

### 6.3 Timing budget (Core 1, per 10 ms tick)
IMU I²C read ≈ 0.5–1.0 ms; fusion+angles ≈ 0.1 ms; threshold+period ≈ 0.05 ms; display (amortised, only every 10th tick) ≈ 2–4 ms that tick; SD row (every 100th tick) ≈ 2–15 ms that tick. Worst-case tick (display + log coincide) must stay < 10 ms; if exceeded, the SD write yields to the next tick (deferred-write queue, §8.8). Steady-state CPU load on Core 1 ≈ 15–25 %.

### 6.4 Concurrency rules
- Shared SPI bus (TFT+SD): all access wrapped in `spi_lock` (FreeRTOS mutex); CS discipline per §9.1.
- `SharedState`: protected by `state_mutex`; writers copy-in under lock, readers copy-out — no long holds.
- Encoder counts accumulate in an ISR-safe `volatile` and are consumed in the input scan.
- No dynamic allocation in the realtime loop after init (static buffers; ring buffers pre-allocated).

---

## 7. Data design

### 7.1 Core data types (these become `include/types.h`)

```c
typedef enum { ST_NORMAL=0, ST_WARNING=1, ST_DANGER=2, ST_SENSOR_ERR=3 } status_t;

typedef struct {                 // raw IMU sample
    float ax, ay, az;            // g
    float gx, gy, gz;            // deg/s
    uint32_t t_ms;               // monotonic timestamp (millis)
    bool ok;                     // false on read fault
} imu_raw_t;

typedef struct {                 // calibration set (persisted in NVS)
    float accel_bias[3];
    float gyro_bias[3];
    float accel_scale[3];
    float zero_roll_deg;
    float zero_pitch_deg;
    uint32_t crc;                // integrity
} cal_t;

typedef struct {                 // fused attitude
    float roll_deg, pitch_deg;   // after zero-offset
    float roll_rate_dps, pitch_rate_dps;
    uint32_t t_ms;
} attitude_t;

typedef struct {                 // oscillation periods
    float roll_period_s;         // 0 = n/a (below amplitude gate)
    float pitch_period_s;
} period_t;

typedef struct {                 // ISO + epoch time
    char  iso[20];               // "YYYY-MM-DDTHH:MM:SS"
    char  date[11];              // "YYYY-MM-DD"
    char  time[9];               // "HH:MM:SS"
    uint32_t epoch;
    enum { RTC_OK, RTC_NO_RTC, RTC_INVALID } rtc_status;
} timestamp_t;

typedef struct {                 // one threshold event (R1 §F.2)
    uint32_t event_id;
    uint32_t start_ms, end_ms;
    float max_roll, max_pitch;
    float roll_thr, pitch_thr;
    enum { EV_ROLL_WARN, EV_ROLL_DANGER, EV_PITCH_WARN, EV_PITCH_DANGER, EV_COMBINED } type;
    status_t status;
    bool active;
} event_t;

typedef struct {                 // configuration (NVS + /config.json)
    float roll_warn, roll_danger;
    float pitch_warn, pitch_danger;
    uint8_t brightness_pct;      // 10..100
    bool buzzer_on;
    bool logging_on;
    uint8_t log_rate_hz;         // 1,5,10
    float comp_alpha;            // fusion constant (default 0.98)
    uint32_t crc;
} config_t;

typedef struct {                 // realtime → comms snapshot (mutex-protected)
    attitude_t att;
    period_t   per;
    status_t   status;
    float      batt_v;
    timestamp_t ts;
    bool sd_ok, rtc_ok, imu_ok;
} shared_state_t;
```

### 7.2 Persistent storage

| Store | Medium | Content | Write trigger |
|---|---|---|---|
| `cfg` namespace | NVS (flash) | `config_t`, `cal_t` (CRC-checked) | on Save/Calibrate |
| `/config.json` | SD (FAT32) | human-editable mirror of `config_t` | on Save; read at boot if present |
| `/logs/YYYY-MM-DD_continuous.csv` | SD | continuous rows (R1 §F.1) | 1/5/10 Hz |
| `/logs/events.csv` | SD | event rows (R1 §F.2) | on event close |
| `/logs/daily_summary.csv` | SD | one row/day (R1 §F.3) | date rollover |
| `/errors.log` | SD | fault records | on `err_raise` |

Config precedence at boot: NVS is authoritative; if `/config.json` exists and parses, it overrides NVS and is then written back to NVS (lets a user edit the card). Corrupt either source → `cfg_default()`.

### 7.3 CSV schemas
Exactly as frozen in R1 §F (column lists reproduced in Appendix 18.2). The logger writes the header when a file is created and never reorders columns.

### 7.4 In-RAM buffers

| Buffer | Size | Purpose |
|---|---|---|
| `cont_row_buf` | 1 row (~160 B) | format-before-write |
| `sd_fallback_ring` | 32 rows | hold rows if card briefly absent (Risk R5) |
| `cog_trail` (comms only) | 256 (roll,pitch) pts | PC snake-trail stream |
| `period_window` | 8 crossings ×2 axes | period averaging |

### 7.5 SharedState contract
`shared_state_t` is the **only** data crossing the core boundary. `rt_publish(const shared_state_t*)` (Core 1) and `comms_snapshot(shared_state_t*)` (Core 0) both take `state_mutex` for the copy only. No pointers into realtime buffers are shared.

---

## 8. Detailed module design

Each module lists: **Responsibility · Interface (header) · State/Data · Algorithm · Errors · Depends on.** Function names are the contract for the `.h` files.

### 8.1 `sensor_driver` (L1)
- **Responsibility:** init and read the IMU over I²C; deliver `imu_raw_t` at 100 Hz; recover the bus on fault.
- **Interface:**
```c
bool      imu_init(void);
bool      imu_read(imu_raw_t* out);
bool      imu_present(void);
bool      imu_recover(void);
```
- **State/Data:** I²C handle, range config (±4 g / ±500 °/s default), WHO_AM_I.
- **Algorithm:** burst-read accel+gyro registers; scale to g and °/s; stamp `t_ms`.
- **Errors:** on NAK/timeout → `ok=false`, retry ×3, `imu_recover()` (bus reset); after N fails raise `ERR_SENSOR`.
- **Depends on:** Wire, error_handler.

### 8.2 `imu_calibration` (L2)
- **Responsibility:** offset/scale calibration, zero-reference, startup self-test.
- **Interface:**
```c
bool cal_load(cal_t* c);            bool cal_save(const cal_t* c);
void cal_apply(imu_raw_t* io, const cal_t* c);
bool cal_zero_now(const attitude_t* now, cal_t* c);   // capture level reference
bool cal_gyro_bias(cal_t* c);       // average while still
selftest_t selftest_run(void);      // returns per-subsystem pass/fail
```
- **Algorithm:** gyro bias = mean of N still samples; zero = current roll/pitch stored as offsets; self-test checks IMU id, |accel|≈1 g, gyro≈0 at rest, RTC tick, SD writable.
- **Errors:** never overwrite a good `cal_t` with a failed run; CRC on save/load.
- **Depends on:** sensor_driver, sd/rtc (self-test), NVS.

### 8.3 `sensor_fusion_filter` (L3)
- **Responsibility:** fuse gyro+accel into drift-stable angles.
- **Interface:**
```c
void   fusion_init(float alpha);
void   fusion_update(const imu_raw_t* s, float dt, attitude_t* out);
void   fusion_reset(const imu_raw_t* seed);
```
- **Algorithm:** complementary filter (§11.1), α from config (0.98 default). If BNO055 is fitted instead, this module reads on-chip Euler angles and bypasses the filter (compile-time `USE_BNO055`).
- **Errors:** clamp `dt` to [1 ms, 50 ms]; on NaN → `fusion_reset` from accel.
- **Depends on:** none (pure math) — host-unit-testable.

### 8.4 `pitch_roll_calculation` (L3)
- **Responsibility:** apply zero-offset, axis/sign convention, range-check, expose display/log values.
- **Interface:**
```c
void angles_finalize(attitude_t* a, const cal_t* c);  // subtract zero refs, apply sign
bool angles_sane(const attitude_t* a);                // |angle| <= 90, no NaN
```
- **Algorithm:** roll/pitch −= zero refs; sign per convention (pitch + bow-up, roll + starboard).
- **Errors:** flag implausible jumps (> 60°/tick) to `error_handler` as soft warning.

### 8.5 `threshold_detector` (L3)
- **Responsibility:** classify NORMAL/WARNING/DANGER with hysteresis + debounce; open/close events.
- **Interface:**
```c
status_t threshold_eval(const attitude_t* a, const config_t* c);
bool     event_poll(event_t* out);   // returns true when an event closes
```
- **State/Data:** current status, active `event_t` (peak tracking), hysteresis band, min-duration timer.
- **Algorithm:** §11.3 (set above threshold; clear below threshold − 2°; min event 1 s).
- **Errors:** SENSOR_ERR status if `angles_sane` false.

### 8.6 `period_calculation` (L3)
- **Responsibility:** measure roll & pitch oscillation period via zero-crossing timing.
- **Interface:**
```c
void   period_update(float roll, float pitch, uint32_t t_ms);
period_t period_get(void);
```
- **Algorithm:** §11.2 (hysteresis ±0.5°, min-amplitude gate, upward-crossing interval, 8-sample rolling mean; reject < 1 s or > 60 s).
- **Errors:** below gate → period 0 (n/a).

### 8.7 `rtc_time_manager` (L2)
- **Responsibility:** provide timestamps; set/validate RTC; NTP set when Wi-Fi up.
- **Interface:**
```c
bool rtc_init(void);     timestamp_t rtc_now(void);
bool rtc_set(uint32_t epoch);     bool rtc_valid(void);
```
- **Algorithm:** read DS3231; if absent/invalid → fall back to `millis()+boot_epoch`, set `rtc_status`.
- **Errors:** every produced timestamp carries `rtc_status` so downstream marks relative time.

### 8.8 `sd_card_logger` (L2)
- **Responsibility:** create/rotate daily files; append continuous/event/summary rows; crash-safe writes; RAM fallback.
- **Interface:**
```c
bool sd_init(void);
void log_continuous(const shared_state_t* s);
void log_event(const event_t* e);
void log_summary(const daily_t* d);
void sd_flush(void);     sd_status_t sd_state(void);
```
- **Algorithm:** open with date-named path; write header on create; `print`+`flush`+`close` per row (or per N) to survive power loss (Risk R5); on write fail buffer into `sd_fallback_ring`, set `sd_status=ERR`, retry init on a timer; flush ring on reinsert.
- **Errors:** never blocks the realtime loop > budget; deferred-write queue defers a row to next tick if the tick is full (§6.3).
- **Depends on:** sd_driver (SPI, `spi_lock`), rtc_time_manager, config.

### 8.9 `daily_report_generator` (L3)
- **Responsibility:** accumulate the day and emit one summary row.
- **Interface:**
```c
void accum_update(const shared_state_t* s, const event_t* closed);
void summary_emit(void);     // on rollover
void accum_checkpoint(void); // 60 s NVS persist
```
- **Algorithm:** running max/avg roll & pitch, max periods, warn/danger counts, batt min/max; reset at rollover; checkpoint guards reboot.
- **Errors:** mark partial day if reboot detected mid-day.

### 8.10 `display_ui` (L3) + `input_driver` (L1)
- **Responsibility:** render all screens; own the UI state machine; read encoder/KEY0 and translate to the 5 control verbs.
- **Interface:**
```c
void ui_init(void);
void ui_tick(const shared_state_t* s);     // called at 10 Hz
ui_event_t input_poll(void);               // TURN_CW/CCW, PRESS, HOLD, KEY_SHORT, KEY_LONG
void ui_set_brightness(uint8_t pct);
```
- **State/Data:** `ui_state` (HOME, MENU, EDIT, CALIB, see §10.1), menu index, edit target, hint timer.
- **Algorithm:** map inputs per R3 control table; partial redraw of changed regions only (no full-screen clears at 10 Hz to avoid flicker).
- **Errors:** if TFT init fails → run headless (logging/alarms continue), retry init; never block loop on display.
- **Depends on:** display_driver (TFT_eSPI, `spi_lock`), input_driver (ESP32Encoder + GPIO), configuration_manager.

### 8.11 `alarm_manager` (L3)
- **Responsibility:** drive R/Y/G LEDs + buzzer + on-screen banner from status; handle acknowledge.
- **Interface:**
```c
void alarm_set(status_t s);     void alarm_ack(void);
void alarm_tick(void);          // blink timing, buzzer pattern
bool alarm_active(void);
```
- **Algorithm:** LED reflects status always; buzzer per `buzzer_on`; danger blink until ack; ack silences buzzer but banner/LED persist until status clears (hysteresis). Colours per MSC.302(87) (R7).
- **Errors:** ambiguous state → most severe; buzzer auto-timeout safeguard.

### 8.11.1 `led/buzzer driver` (L1)
```c
void io_init(void);  void led_set(status_t s);  void buzzer(bool on); void buzzer_beep(uint16_t ms);
```

### 8.12 `wifi_dashboard` / `serial_streamer` (L3, Core 0)
- **Responsibility:** serve live data + COG trail to a PC/tablet; stream CSV over USB-serial.
- **Interface:**
```c
void net_start(void);  void net_stop(void);
void comms_task(void* arg);   // Core 0 task: snapshot + push
void serial_stream_row(const shared_state_t* s);
```
- **Algorithm:** AsyncWebServer + WebSocket pushes JSON {roll,pitch,period,status} at 5–10 Hz and a rolling COG trail; serial prints CSV-compatible lines for PC plotting. Disabled by default to protect battery (R1).
- **Errors:** runs on Core 0; Wi-Fi drop never affects realtime; auto-reconnect.

### 8.13 `configuration_manager` (L2)
- **Responsibility:** load/validate/save config from NVS + `/config.json`; serve `config_t` to all.
- **Interface:**
```c
void cfg_load(config_t* c);   bool cfg_save(const config_t* c);
bool cfg_validate(config_t* c);   void cfg_default(config_t* c);
```
- **Algorithm:** precedence per §7.2; `cfg_validate` enforces danger ≥ warn+2, ranges, CRC; keeps `config.bak`.
- **Errors:** corrupt → defaults, raise soft warning.

### 8.14 `error_handler` / `watchdog` (L2, cross-cutting)
- **Responsibility:** central error codes, status flags, safe-state policy, HW + task watchdog.
- **Interface:**
```c
void wdt_init(void);   void wdt_feed(task_id_t id);
void err_raise(err_code_t code, const char* ctx);
void enter_safe_state(void);     // never drives any control output (there are none)
```
- **Algorithm:** each task registers with Task WDT and feeds ≥ 2 Hz; on hang → reset; on boot, log last reset reason to `/errors.log`; soft errors set flags surfaced in CSV `status` and on screen.
- **Errors:** this *is* the handler; guarantees no unsafe output exists by design.

---

## 9. Interface design

### 9.1 Hardware interfaces (authoritative pin map — single source of truth, becomes `pins_config.h`)

| Function | ESP32-S3 GPIO | Bus / type | Device |
|---|---|---|---|
| I²C0 SDA (`Wire`) | GPIO8 | I²C bus 0 | MPU-6050 (0x68) |
| I²C0 SCL (`Wire`) | GPIO9 | I²C bus 0 | MPU-6050 |
| I²C1 SDA (`Wire1`) | GPIO15 | I²C bus 1 | DS3231 (0x68) + EEPROM (0x57) |
| I²C1 SCL (`Wire1`) | GPIO16 | I²C bus 1 | DS3231 |
| SPI SCK | GPIO12 | SPI (shared) | TFT + SD |
| SPI MOSI | GPIO11 | SPI (shared) | TFT + SD |
| SPI MISO | GPIO13 | SPI (shared) | SD |
| TFT CS | GPIO10 | SPI CS | ST7789 |
| TFT DC | GPIO17 | GPIO | ST7789 |
| TFT RES | GPIO18 | GPIO | ST7789 |
| TFT BLK | GPIO21 | PWM (LEDC) | backlight dim |
| SD CS | GPIO14 | SPI CS | microSD |
| ENC CLK | GPIO4 | GPIO (ISR) | EC11 A |
| ENC DT | GPIO5 | GPIO (ISR) | EC11 B |
| ENC SW | GPIO6 | GPIO (pull-up) | EC11 press |
| KEY0 | GPIO7 | GPIO (pull-up) | button |
| LED green | GPIO38 | GPIO | status |
| LED yellow | GPIO39 | GPIO | status |
| LED red | GPIO40 | GPIO | status |
| Buzzer | GPIO41 | GPIO / PWM | active buzzer |
| Battery sense | GPIO2 | ADC1_CH1 | ÷2 divider |

Bus addresses: MPU-6050 `0x68`, DS3231 `0x68`-RTC + `0x57` EEPROM (no clash — RTC and IMU share 0x68 on **different** buses? No: both on I²C → **conflict**). **Resolution:** DS3231's RTC is `0x68`, identical to MPU-6050. They **cannot** share one I²C bus. Design decision: **either** (a) put the RTC on a **second I²C bus** (`Wire1` on GPIO15/16), **or** (b) use an IMU at a different address. V1 uses option (a): `Wire` (GPIO8/9) = MPU-6050; `Wire1` (GPIO15/16) = DS3231. *(See Risk OI-1; this corrects the single-bus assumption in earlier drafts.)*

> Updated I²C allocation: **Wire** SDA8/SCL9 → MPU-6050 (0x68); **Wire1** SDA15/SCL16 → DS3231 (0x68) + its EEPROM (0x57). TFT/SD SPI unchanged. CS-less-TFT fallback per R2 §3.3 still applies.

### 9.2 File interface
CSV files per R1 §F / Appendix 18.2; UTF-8, `\n` line endings, no embedded commas in fields. Config as JSON (`ArduinoJson`). Error log as plain text lines `ISO,code,context`.

### 9.3 Communications interface (optional, Core 0)
- **HTTP/WebSocket:** `GET /` dashboard page; WS endpoint pushes JSON frames `{t,roll,pitch,rollT,pitchT,status,trail[]}` at 5–10 Hz.
- **USB serial:** 115200 baud; line format = continuous-CSV columns (R1 §F.1) for direct PC plotting/Excel import.
- Neither is type-approved; demo only.

### 9.4 User interface
Per R3: screens HOME / SETTINGS / EDIT / CALIBRATE + alarm overlay; control verbs Turn=move/adjust, Press=select/confirm, Press-hold=calibrate, KEY0=back/acknowledge, KEY0-hold=brightness.

---

## 10. State machines

### 10.1 UI state machine

```
            ┌─────────┐  selftest pass
  [BOOT] ──►│ SELFTEST│──────────────► [HOME]
            └─────────┘   fail→degraded badge, still→HOME
   HOME  --press-->            MENU
   HOME  --turn-->             HOME (cycle secondary field)
   HOME  --press_hold-->       CALIBRATE
   HOME  --key0(alarm)-->      ack alarm (stay HOME)
   HOME  --key0_hold-->        brightness cycle (stay HOME)
   MENU  --turn-->             MENU (move highlight)
   MENU  --press(value)-->     EDIT
   MENU  --press(action)-->    run (Calibrate / Save&Exit)
   MENU  --key0-->             HOME
   EDIT  --turn-->             EDIT (adjust, accel)
   EDIT  --press-->            save → MENU
   EDIT  --key0-->             cancel → MENU
   CALIB --press-->            capture → HOME
   CALIB --key0-->             HOME
   ANY   --threshold crossed--> draw ALARM overlay (modal); ack via KEY0/press
```

### 10.2 Alarm state machine

```
  NORMAL ──(roll/pitch ≥ warn)──► WARNING ──(≥ danger)──► DANGER
     ▲                               │  ▲                    │
     └──(< warn−hyst)────────────────┘  └──(< danger−hyst)───┘
  WARNING/DANGER: LED+banner(+buzzer). ACK → buzzer off, visual stays
  until level drops below (threshold − hysteresis). Event opened on enter,
  closed (logged) on return to NORMAL.
```

### 10.3 System lifecycle

```
 power-on → bootloader → init drivers → cfg_load → cal_load → selftest
   → start task_realtime(Core1) + task_comms(Core0) → RUN
   (fault) → err_raise/log → (hang) → Task-WDT reset → boot (logs reason)
```

---

## 11. Algorithms

### 11.1 Sensor fusion (complementary)
```
accel_roll  = atan2(ay, az) * 57.2958
accel_pitch = atan2(-ax, sqrt(ay*ay + az*az)) * 57.2958
roll  = α*(roll  + gx*dt) + (1-α)*accel_roll
pitch = α*(pitch + gy*dt) + (1-α)*accel_pitch     // α = 0.98
rate  = gyro (low-pass, τ≈50 ms)
```
Gyro-dominant α rejects linear-acceleration spikes (Risk R3); accel corrects long-term drift (Risk R2). Kalman is an optional upgrade with the same interface.

### 11.2 Period (zero-crossing)
```
gate: only run if |angle| peak in window ≥ AMP_GATE (default 1.0°)
hysteresis band ±0.5° around zero to debounce noise
detect upward zero-crossing (− to +); t_cross[n]
period = mean( t_cross[n] − t_cross[n−1] ) over last 8 crossings
reject if period < 1 s or > 60 s → output 0 (n/a)
```

### 11.3 Threshold + hysteresis
```
mag = |angle|
enter WARNING if mag ≥ warn;  enter DANGER if mag ≥ danger
clear to lower level only if mag < (level_threshold − HYST), HYST=2°
event opens on first WARNING/DANGER; min duration 1 s to log;
peak roll/pitch tracked while open; closes on return to NORMAL
```

### 11.4 Calibration
Gyro bias = mean of 200 still samples (2 s); zero-reference = current fused roll/pitch stored as offsets; applied as subtraction downstream. Self-test gates logging if IMU/RTC/SD checks fail.

### 11.5 Battery estimate
`v = adc_mV * 2 (divider) ; %≈ clamp((v−3.3)/(4.2−3.3))`; averaged over 8 samples; min/max fed to daily summary.

---

## 12. Error handling, fault tolerance & watchdog

| Fault | Detection | Response | Surfaced as |
|---|---|---|---|
| IMU dropout | read NAK/timeout ×N | freeze last value, `ST_SENSOR_ERR`, retry/recover | screen "SENSOR ERR", CSV `status`, LED |
| No / bad RTC | `rtc_valid()` false | relative time fallback | `rtc_status=NO_RTC` in every row |
| SD missing / write fail | `sd_init`/write error | RAM ring buffer, retry, keep running | `sd_status=ERR`, icon |
| Config corrupt | CRC/JSON fail | `cfg_default()` + `config.bak` | soft warning |
| Low battery | ADC threshold | warn, clean flush before cutoff | banner |
| Task hang | Task WDT starve | reset, log reason | `/errors.log` |
| SPI bus stuck | transaction timeout | bus reset, re-init device | error log |

Principle: **fail operational and visible** — a peripheral fault degrades function but never stops measurement/alarm, and is always indicated. No fault path can produce a control output (none exists).

---

## 13. Resource budget

### 13.1 Memory (ESP32-S3: 512 KB SRAM, ≥8 MB flash, optional PSRAM)

| Item | Est. RAM |
|---|---|
| Firmware static + stacks (2 tasks) | ~40–60 KB |
| TFT_eSPI frame/sprite buffers | ~20–60 KB (sprites optional) |
| Buffers (§7.4) | ~6 KB |
| Wi-Fi/Async stack (Core 0, optional) | ~40–50 KB |
| Headroom | > 250 KB free |

Flash: code ≈ 0.9–1.4 MB; ample in 8/16 MB parts. COG trail / large history → PSRAM if enabled.

### 13.2 CPU
Core 1 steady ≈ 15–25 % (§6.3); Core 0 bursty for comms. Worst-case tick bounded by deferred SD write.

### 13.3 Power (R1 §D)
~90–140 mA (Wi-Fi off) / 180–250 mA (Wi-Fi on); 3000 mAh cell → ~8–20 h. Backlight is the largest controllable load (PWM dim helps).

---

## 14. Build, configuration & coding standards

### 14.1 Toolchain
PlatformIO (preferred) or Arduino IDE 2.x; board `esp32-s3-devkitc-1`; C++17. Libraries pinned in `platformio.ini`. CI optional (host build of pure modules + cppcheck).

### 14.2 Repository structure (per R1 §H, refined)
```
ship-roll-monitor-poc/
├── platformio.ini
├── firmware/
│   ├── src/main.cpp                  # init + scheduler + task creation
│   ├── include/                      # the headers = this SDD's interfaces
│   │   ├── types.h  config.h  pins_config.h  version.h
│   ├── drivers/  (sensor,rtc,sd,display,input,io,adc)
│   ├── modules/  (fusion,angles,threshold,period,logger,report,
│   │             ui,alarm,calibration,rtc_time,configmgr,comms,errorwdt)
│   └── config/config.example.json
├── dashboard/ (index.html, app.js, pc_plotter.py)
├── docs/  (this SDD, R1–R3, pin_map, sequence diagrams)
├── test/  (host unit tests for fusion/period/threshold)
├── test_data/  (sample CSVs)
├── bom/  mechanical/  README.md
```

### 14.3 Coding standards
- C++17, no exceptions/RTTI; `-Wall -Wextra`.
- No dynamic allocation in realtime loop after init.
- One module = one `.h`/`.cpp`; headers expose only the contract in §8.
- All tunables in `config.h`/`pins_config.h`; no magic numbers in logic.
- Doxygen comments on public functions; `clang-format` enforced.
- MISRA-C influence where practical (advisory for POC, mandatory for product).

---

## 15. Verification mapping
Each module ships with the test it satisfies in the POC test plan (R1 §I):

| Module | Test (R1 §I) |
|---|---|
| sensor_driver / fusion / angles | Sensor connectivity, Static angle, Manual tilt |
| threshold_detector / alarm_manager | Threshold alarm test |
| sd_card_logger | SD write/read, Long-duration logging, SD-missing |
| rtc_time_manager | RTC timestamp, RTC-missing |
| period_calculation | Manual tilt (period within ±10 %) |
| configuration_manager / imu_calibration | Calibration / self-test |
| display_ui / input_driver | UI navigation (manual), brightness |
| daily_report_generator | Long-duration logging → summary row |
| wifi/serial | Data import / graph test |
| error_handler/watchdog | All failure cases |

Pure modules (fusion, period, threshold) additionally have **host unit tests** in `/test`.

---

## 16. Requirements traceability matrix
Customer POC requirements (R4 items 1–15) → design elements.

| Req (R4) | Requirement | Design element(s) |
|---|---|---|
| 1 | Real-time roll & pitch | §8.3–8.4, §11.1 |
| 2 | Accel/gyro/IMU | §8.1 sensor_driver (MPU-6050) |
| 3 | Best MCU | ESP32-S3 (R1 §C); §5.4 cores |
| 4 | Daily data on SD | §8.8, §7.2, Appendix 18.2 |
| 5 | Threshold event records | §8.5, §8.8 events.csv |
| 6 | Date/time per record | §8.7 rtc_time_manager |
| 7 | RTC needed? which | DS3231, §9.1 (on Wire1) |
| 8 | Table format for plotting | §7.3 CSV schemas |
| 9 | 3 CSV formats | Appendix 18.2 (F.1/F.2/F.3) |
| 10 | Local real-time display | §8.10 display_ui, R3 |
| 11 | Wi-Fi/serial for PC | §8.12, §9.3 |
| 12 | G/Y/R alarm indicators | §8.11 alarm_manager, §10.2 |
| 13 | Calibration (zero/offset/self-test) | §8.2, §11.4 |
| 14 | Period measurement | §8.6, §11.2 |
| 15 | Proxy COG visualization | §8.12 (PC dashboard trail) |

All 15 covered. Deliverable docs A–J (R1) referenced throughout.

---

## 17. Risks & open items

| ID | Item | Status / action |
|---|---|---|
| OI-1 | DS3231 and MPU-6050 share I²C address 0x68 | **Resolved in design:** RTC on second bus `Wire1` (GPIO15/16). Confirm board pins free. |
| OI-2 | TFT may lack a CS pin (CS-less board) | If so, SD on 2nd SPI bus (R2 §3.3). Verify on hardware. |
| OI-3 | MPU-6050 accuracy ~±0.5–1° dynamic | Expectation set (A-ACC); BNO055 drop-in if needed (§8.3). |
| R2/R3 | Drift / vibration | Complementary α, gates (§11). |
| R4 | Wi-Fi brown-out | Comms on Core 0, boost headroom. |
| R5 | SD power-loss corruption | flush+close, RAM ring, temp-then-rename. |
| OI-4 | Encoder PPR/detents vary | Confirm EC11 20 PPR; ESP32Encoder config. |

---

## 18. Appendices

### 18.1 Pin map
See §9.1 (single source of truth → `pins_config.h`).

### 18.2 CSV schemas (frozen, from R1 §F)
**Continuous (F.1):** `timestamp,date,time,roll_deg,pitch_deg,roll_rate_dps,pitch_rate_dps,accel_x_g,accel_y_g,accel_z_g,roll_period_sec,pitch_period_sec,status,event_id`
**Events (F.2):** `event_id,start_timestamp,end_timestamp,max_roll_deg,max_pitch_deg,roll_threshold_deg,pitch_threshold_deg,event_duration_sec,event_type,status`
**Daily summary (F.3):** `date,total_runtime_min,max_roll_deg,max_pitch_deg,avg_roll_deg,avg_pitch_deg,max_roll_period_sec,max_pitch_period_sec,total_warning_events,total_danger_events,sd_status,battery_min_v,battery_max_v`

### 18.3 Key sequence diagrams

**Sample → log (per second):**
```
Timer(10ms) → sensor_driver.read → calibration.apply → fusion.update
   → angles.finalize → threshold.eval → period.update → rt_publish(SharedState)
[every 100ms] → display_ui.tick
[every 1000ms] → rtc.now → sd_logger.log_continuous → (flush) ; battery.sample
```

**Threshold event:**
```
threshold.eval → enter WARNING → alarm_manager.set(WARNING) → LED+banner(+buzzer)
   ... peak tracked ... → return NORMAL → event_poll → sd_logger.log_event(events.csv)
user KEY0 → alarm_manager.ack → buzzer off (visual persists to hysteresis clear)
```

**Edit a threshold (UI):**
```
HOME --press--> MENU --turn--> highlight "Roll danger" --press--> EDIT
EDIT --turn--> value± (accel) --press--> cfg_validate → cfg_save(NVS+json) → MENU
```

---

*End of SDD v1.0. On approval, the §8 interfaces and §9.1 pin map convert directly into `include/*.h` and the repo skeleton (§14.2).*
