/*
 * Shipboard Roll/Pitch Monitor — POC Firmware v1.0
 * ESP32-S3 DevKitC-1 · SSD1306 OLED 128×64 · MPU-6050
 *
 * Hard scope guard: MEASURE / DISPLAY / LOG / REPORT only.
 * No control outputs of any kind (no stabilisers, ballast, motors, fins).
 *
 * Architecture (SDD §5.4):
 *   task_realtime  Core 1 pri 5 — IMU+fusion+threshold+alarm+period+display (10 ms tick)
 *   task_comms     Core 0 pri 3 — serial heartbeat; Wi-Fi dashboard added later
 *   SharedState    mutex-protected snapshot crossing the core boundary
 *
 * IMU and display live in the same task because they share the I2C bus.
 * Splitting them onto separate tasks would just mean they block each other
 * through a mutex. The OLED driver uses partial area updates after the first
 * full frame so display service does not monopolize the 100 Hz sensor loop.
 */
#include <Arduino.h>
#include <Wire.h>
#include <U8g2lib.h>

#include "pins_config.h"
#include "config.h"
#include "configuration_manager.h"
#include "types.h"
#include "version.h"
#include "input_driver.h"
#include "sensor_driver.h"
#include "imu_calibration.h"
#include "sensor_fusion_filter.h"
#include "pitch_roll_calculation.h"
#include "display_driver.h"
#include "display_ui.h"
#include "threshold_detector.h"
#include "alarm_manager.h"
#include "period_calculation.h"
#include "rtc_time_manager.h"
#include "sd_card_logger.h"
#include "daily_report_generator.h"
#include "self_test.h"
#include "wifi_dashboard.h"

// ---------------------------------------------------------------------------
// Configuration & calibration — written once in setup(), read-only after
// ---------------------------------------------------------------------------
static config_t g_cfg;
static cal_t    g_cal;
static SemaphoreHandle_t g_cfg_mutex = NULL;
static SemaphoreHandle_t g_sd_retest_sem = NULL;

static char g_i2c_str[12] = "n/a";

// ---------------------------------------------------------------------------
// SharedState — written by task_realtime (Core 1), read by task_comms (Core 0)
// ---------------------------------------------------------------------------
static attitude_t        g_shared_att      = {};
static status_t          g_shared_status   = ST_NORMAL;
static period_t          g_shared_per      = {};
static imu_raw_t         g_shared_raw      = {};   // accel x/y/z for CSV
static uint32_t          g_shared_act_eid  = 0;    // active event ID (0=none)
static event_t           g_shared_evt      = {};   // last closed event
static bool              g_shared_evt_rdy  = false;
static SemaphoreHandle_t g_state_mutex     = NULL;

// Scan I2C bus for known device addresses (fast — 3 probes, ~3 ms total)
static void selftest_scan_i2c(char* out, size_t len) {
    const uint8_t kAddrs[] = { 0x3C, 0x68, 0x69 };
    size_t pos = 0;
    out[0] = '\0';
    for (uint8_t i = 0; i < 3 && pos < len - 1; i++) {
        Wire.beginTransmission(kAddrs[i]);
        if (Wire.endTransmission() == 0) {
            pos += snprintf(out + pos, len - pos, "%02X ", kAddrs[i]);
        }
    }
    if (pos > 0 && out[pos - 1] == ' ') out[pos - 1] = '\0'; // trim trailing space
    if (out[0] == '\0') strncpy(out, "none", len);
}

static bool dashboard_read_config(config_t* out) {
    if (!out) return false;
    if (g_cfg_mutex == NULL) {
        *out = g_cfg;
        return true;
    }
    if (xSemaphoreTake(g_cfg_mutex, pdMS_TO_TICKS(10)) != pdTRUE) {
        return false;
    }
    *out = g_cfg;
    xSemaphoreGive(g_cfg_mutex);
    return true;
}

static bool dashboard_write_config(const config_t* in) {
    if (!in) return false;
    config_t copy = *in;
    cfg_validate(&copy);

    if (g_cfg_mutex != NULL) {
        if (xSemaphoreTake(g_cfg_mutex, pdMS_TO_TICKS(50)) != pdTRUE) {
            return false;
        }
        g_cfg = copy;
        xSemaphoreGive(g_cfg_mutex);
    } else {
        g_cfg = copy;
    }

    alarm_set_buzzer_enabled(copy.buzzer_on);
    return cfg_save(&copy);
}

// ---------------------------------------------------------------------------
// task_realtime — Core 1, priority 5
//
// 10 ms base tick (vTaskDelayUntil).  Sub-rates dispatched by tick counter:
//   every tick  (100 Hz) : IMU read → calibrate → fuse → threshold → alarm
//                          + encoder/button reads → page navigator
//   every 10th  (10 Hz)  : display (page-aware)
//   every 10th  (10 Hz)  : publish SharedState for comms/dashboard task
// ---------------------------------------------------------------------------
static void task_realtime(void*) {
    TickType_t       wake_tick    = xTaskGetTickCount();
    const TickType_t kTickPeriod  = pdMS_TO_TICKS(CFG_SAMPLE_MS); // 10 ms

    imu_raw_t  raw        = {};
    attitude_t att        = {};
    status_t   status     = ST_NORMAL;
    uint32_t   prev_t_ms  = millis();
    uint32_t   tick       = 0;
    bool       imu_ok     = imu_present();
    uint32_t   disp_ok_ms = millis();
    uint32_t   disp_recover_ms = 0;

    for (;;) {
        uint32_t now = millis();

        // ---- Input events --------------------------------------------------
        input_event_t input_ev = input_poll(now);
        ui_action_t ui_action = {};
        config_t cfg_save_copy = {};
        bool cfg_save_copy_valid = false;
        uint8_t contrast_to_apply = g_cfg.contrast;

        if ((status == ST_WARNING || status == ST_DANGER) &&
            input_ev == INPUT_KEY_SHORT) {
            ui_action.ack_alarm = true;
            input_ev = INPUT_NONE;
        }

        if (input_ev != INPUT_NONE &&
            xSemaphoreTake(g_cfg_mutex, pdMS_TO_TICKS(2)) == pdTRUE) {
            ui_action = ui_handle_input(input_ev, &att, &g_cfg, &g_cal);
            if (ui_action.save_config || ui_action.contrast_changed) {
                cfg_save_copy = g_cfg;
                cfg_save_copy_valid = true;
                contrast_to_apply = g_cfg.contrast;
            }
            xSemaphoreGive(g_cfg_mutex);
        }

        if (ui_action.ack_alarm) {
            alarm_ack();
        }
        if (ui_action.contrast_changed) {
            display_set_contrast(contrast_to_apply);
            Serial.printf("[ui] OLED contrast=%u\n", contrast_to_apply);
        }
        if (ui_action.save_config && cfg_save_copy_valid) {
            alarm_set_buzzer_enabled(cfg_save_copy.buzzer_on);
            cfg_save(&cfg_save_copy);
        }
        if (ui_action.save_calibration) {
            cal_save(&g_cal);
            Serial.printf("[ui] Zero calibration saved: roll=%.2f pitch=%.2f\n",
                          g_cal.zero_roll_deg, g_cal.zero_pitch_deg);
        }
        if (ui_action.run_selftest) {
            alarm_selftest_start();
            selftest_scan_i2c(g_i2c_str, sizeof(g_i2c_str));
            if (g_sd_retest_sem != NULL) {
                xSemaphoreGive(g_sd_retest_sem);
            }
            Serial.println("[rt] Self-test page entered");
        }

        // ---- 100 Hz: IMU → fuse → threshold → period --------------------
        if (imu_read(&raw)) {
            cal_apply(&raw, &g_cal);

            float dt = (raw.t_ms - prev_t_ms) * 0.001f;
            if (dt < 0.001f || dt > 0.050f) dt = CFG_SAMPLE_MS * 0.001f;
            prev_t_ms = raw.t_ms;

            fusion_update(&raw, dt, &att);
            angles_finalize(&att, &g_cal);

            status = threshold_eval(&att, &g_cfg);
            alarm_set(status);
            period_update(att.roll_deg, att.pitch_deg, att.t_ms);

            if (!imu_ok) { imu_ok = true; Serial.println("[rt] IMU recovered"); }
        } else if (imu_ok) {
            imu_ok = false;
            alarm_set(ST_SENSOR_ERR);
            Serial.println("[rt] IMU failed — recovering Wire + OLED");
            imu_recover();
            if (display_recover()) disp_ok_ms = now;
            disp_recover_ms = now;
        }

        alarm_tick(now);

        // Forward closed events: print to serial and share with task_comms for SD log
        event_t ev;
        if (event_poll(&ev)) {
            Serial.printf("[rt] EVENT#%lu %s  maxR=%+.1f maxP=%+.1f  dur=%.1fs\n",
                (unsigned long)ev.event_id,
                ev.status == ST_DANGER ? "DANGER" : "WARNING",
                ev.max_roll, ev.max_pitch,
                (ev.end_ms - ev.start_ms) * 0.001f);
            if (xSemaphoreTake(g_state_mutex, pdMS_TO_TICKS(2)) == pdTRUE) {
                g_shared_evt     = ev;
                g_shared_evt_rdy = true;
                xSemaphoreGive(g_state_mutex);
            }
        }

        // ---- 10 Hz: OLED (page-aware) -----------------------------------
        if (tick % 10 == 0) {
            period_t display_per = period_get();
            ui_render_context_t ui_ctx = {};
            ui_ctx.att = &att;
            ui_ctx.per = &display_per;
            ui_ctx.status = status;
            ui_ctx.cfg = &g_cfg;
            ui_ctx.imu_ok = imu_ok;
            ui_ctx.sd_ok = (sd_get_status() == SD_LOG_OK);
            ui_ctx.sd_size_mb = sd_card_size_mb();
            ui_ctx.enc_count = input_encoder_count();
            ui_ctx.enc_sw = input_encoder_pressed();
            ui_ctx.key0 = input_key_pressed();
            ui_ctx.i2c_str = g_i2c_str;
            char net_label[18];
            wifi_dashboard_oled_label(net_label, sizeof(net_label));
            ui_ctx.net_label = net_label;
            ui_ctx.now_ms = now;

            bool display_ok = ui_render(&ui_ctx);
            if (display_ok) {
                disp_ok_ms = now;
            } else if (now - disp_recover_ms > 1000) {
                Serial.printf("[rt] OLED frame failed — recover (last=%lu us fail=%lu)\n",
                              (unsigned long)display_last_frame_us(),
                              (unsigned long)display_fail_count());
                if (display_recover()) disp_ok_ms = now;
                disp_recover_ms = now;
            }
        }

        // Display watchdog: if no good frame lands for 3 s, reset OLED/I2C.
        if (disp_ok_ms != 0 && now - disp_ok_ms > 3000 &&
            now - disp_recover_ms > 1000) {
            Serial.printf("[rt] Display watchdog — recover OLED (last=%lu us fail=%lu)\n",
                          (unsigned long)display_last_frame_us(),
                          (unsigned long)display_fail_count());
            if (display_recover()) disp_ok_ms = now;
            disp_recover_ms = now;
        }

        // ---- 10 Hz: publish SharedState for comms/dashboard task --------
        if (tick % 10 == 0) {
            if (xSemaphoreTake(g_state_mutex, pdMS_TO_TICKS(2)) == pdTRUE) {
                g_shared_att     = att;
                g_shared_status  = status;
                g_shared_per     = period_get();
                g_shared_raw     = raw;
                g_shared_act_eid = event_active_id();
                xSemaphoreGive(g_state_mutex);
            }
        }

        tick++;
        vTaskDelayUntil(&wake_tick, kTickPeriod);
    }
}

// ---------------------------------------------------------------------------
// task_comms — Core 0, priority 3
//
// 25 ms service tick: web/MQTT service runs often; sensor snapshots are copied
// at 10 Hz; serial/SD rows follow the configured logging rate. SD writes can
// block 5–50 ms, so they stay here and never run in task_realtime.
// ---------------------------------------------------------------------------
static void task_comms(void*) {
    timestamp_t prev_ts = {};
    rtc_now(&prev_ts);
    daily_init(prev_ts.date);

    attitude_t att     = {};
    status_t   status  = ST_NORMAL;
    period_t   per     = {};
    imu_raw_t  raw     = {};
    uint32_t   act_eid = 0;
    config_t   cfg_snapshot;
    cfg_defaults(&cfg_snapshot);

    uint32_t last_snapshot_ms = 0;
    uint32_t last_log_ms = 0;

    for (;;) {
        wifi_dashboard_loop();
        uint32_t now_ms = millis();

        if (g_sd_retest_sem != NULL &&
            xSemaphoreTake(g_sd_retest_sem, 0) == pdTRUE) {
            if (sd_get_status() == SD_LOG_OK) {
                Serial.println("[sd] Retest requested; SD already OK");
            } else {
                Serial.println("[sd] Retest requested from self-test");
                sd_init();
            }
        }

        bool snapshot_due = (now_ms - last_snapshot_ms >= 100);
        if (snapshot_due) {
            last_snapshot_ms = now_ms;

            // ---- Snapshot SharedState (lock as briefly as possible) ------
            event_t    evt     = {};
            bool       evt_rdy = false;

            if (xSemaphoreTake(g_state_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
                att     = g_shared_att;
                status  = g_shared_status;
                per     = g_shared_per;
                raw     = g_shared_raw;
                act_eid = g_shared_act_eid;
                evt_rdy = g_shared_evt_rdy;
                if (evt_rdy) {
                    evt              = g_shared_evt;
                    g_shared_evt_rdy = false;  // consume
                }
                xSemaphoreGive(g_state_mutex);
            }

            if (xSemaphoreTake(g_cfg_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
                cfg_snapshot = g_cfg;
                xSemaphoreGive(g_cfg_mutex);
            } else {
                cfg_defaults(&cfg_snapshot);
            }

            // Event rows are written as soon as possible after closure.
            if (evt_rdy) {
                bool warn   = evt.status == ST_WARNING;
                bool danger = evt.status == ST_DANGER;
                daily_update(&att, &per, warn, danger);
                if (cfg_snapshot.logging_on) {
                    sd_log_event(&evt);
                }
            }

            daily_summary_t sum;
            daily_get_summary(&sum);
            wifi_dashboard_update(&att, &per, status,
                                  sd_get_status() == SD_LOG_OK,
                                  act_eid, &sum);
        }

        uint32_t log_interval_ms = 1000;
        if (cfg_snapshot.log_rate_hz == 1 ||
            cfg_snapshot.log_rate_hz == 5 ||
            cfg_snapshot.log_rate_hz == 10) {
            log_interval_ms = 1000 / cfg_snapshot.log_rate_hz;
        }

        if (now_ms - last_log_ms >= log_interval_ms) {
            last_log_ms = now_ms;

            // ---- Serial heartbeat ----------------------------------------
            const char* st_str =
                status == ST_DANGER     ? "DANGER"    :
                status == ST_WARNING    ? "WARNING"   :
                status == ST_SENSOR_ERR ? "SENSOR_ERR": "NORMAL";

            Serial.printf("[io] roll=%+.1f  pitch=%+.1f  [%s]"
                          "  rollP=%.1fs pitchP=%.1fs  sd=%s\n",
                          att.roll_deg, att.pitch_deg, st_str,
                          per.roll_period_s, per.pitch_period_s,
                          sd_get_status() == SD_LOG_OK ? "OK" : "ERR");

            daily_update(&att, &per, false, false);

            // ---- SD logging (no mutex held during writes) ----------------
            if (cfg_snapshot.logging_on) {
                sd_log_continuous(&att, &raw, &per, status, act_eid);

                // Date rollover — write summary and reset (activates once DS3231 fitted)
                timestamp_t curr_ts;
                rtc_now(&curr_ts);
                if (rtc_date_changed(&prev_ts, &curr_ts)) {
                    daily_summary_t sum;
                    daily_get_summary(&sum);
                    sd_log_summary(&sum);
                    daily_init(curr_ts.date);
                }
                prev_ts = curr_ts;
            }
        }

        vTaskDelay(pdMS_TO_TICKS(25));
    }
}

// ---------------------------------------------------------------------------
// setup — runs on the Arduino init task before the scheduler hands over
// ---------------------------------------------------------------------------
void setup() {
    Serial.begin(115200);
    uint32_t t0 = millis();
    while (!Serial && millis() - t0 < 1500) delay(10);

    Serial.println();
    Serial.println("Shipboard Roll/Pitch Monitor " FW_VERSION);
    Serial.printf("Core %d — setup\n", xPortGetCoreID());

    cfg_load(&g_cfg);

    // GPIO
    input_init();
    ui_init();

    alarm_init();   // LED + buzzer pins — do before display so wiring is defined
    alarm_set_buzzer_enabled(g_cfg.buzzer_on);

    // I²C — shared by OLED and MPU-6050
    Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
    Wire.setClock(I2C_CLOCK_HZ);
    Wire.setTimeOut(50);

    display_init();
    display_set_contrast(g_cfg.contrast);
    display_boot_progress("IMU init...", 10);

    bool imu_ok = imu_init();
    display_boot_progress(imu_ok ? "IMU OK" : "IMU FAIL", 30);
    Serial.printf("IMU: %s\n", imu_ok ? "OK" : "FAIL");

    cal_load(&g_cal);
    if (imu_ok) {
        display_boot_progress("Gyro cal 2s...", 50);
        Serial.println("Gyro bias cal — hold still");
        if (cal_gyro_bias(&g_cal)) {
            Serial.printf("Gyro bias: gx=%.3f gy=%.3f gz=%.3f dps\n",
                          g_cal.gyro_bias[0], g_cal.gyro_bias[1], g_cal.gyro_bias[2]);
            cal_save(&g_cal);
        } else {
            Serial.println("Gyro bias cal failed — using zero");
        }
        display_boot_progress("Cal done", 80);
    }

    fusion_init(g_cfg.comp_alpha);
    imu_raw_t seed = {};
    if (imu_ok && imu_read(&seed)) {
        cal_apply(&seed, &g_cal);
        fusion_reset(&seed);
    }

    rtc_init();

    display_boot_progress("SD card init...", 85);
    bool sd_ok = sd_init();
    display_boot_progress(sd_ok ? "SD OK" : "SD NONE", 95);
    Serial.printf("SD: %s\n", sd_ok ? "OK" : "no card / skipping");

    // Brief LED sweep at end of boot to prove all three fire
    alarm_set(ST_WARNING); alarm_tick(0); delay(180);
    alarm_set(ST_DANGER);  alarm_tick(0); delay(180);
    alarm_set(ST_NORMAL);  alarm_tick(0);

    display_boot_progress("Starting tasks...", 100);
    delay(400);

    // Create mutex before tasks start
    g_state_mutex = xSemaphoreCreateMutex();
    g_cfg_mutex   = xSemaphoreCreateMutex();
    g_sd_retest_sem = xSemaphoreCreateBinary();
    configASSERT(g_state_mutex);
    configASSERT(g_cfg_mutex);
    configASSERT(g_sd_retest_sem);

    Serial.printf("Thresholds: roll %.0f/%.0f deg  pitch %.0f/%.0f deg\n",
                  g_cfg.roll_warn, g_cfg.roll_danger,
                  g_cfg.pitch_warn, g_cfg.pitch_danger);

    wifi_dashboard_begin(dashboard_read_config, dashboard_write_config);

    // Spawn FreeRTOS tasks
    xTaskCreatePinnedToCore(task_realtime, "rt",    8192, NULL, 5, NULL, 1);
    xTaskCreatePinnedToCore(task_comms,   "comms", 12288, NULL, 3, NULL, 0);

    Serial.println("Tasks started — KEY0 = acknowledge alarm");
}

// ---------------------------------------------------------------------------
// loop — not used; kept to satisfy Arduino framework
// ---------------------------------------------------------------------------
void loop() {
    vTaskDelay(pdMS_TO_TICKS(1000));
}
