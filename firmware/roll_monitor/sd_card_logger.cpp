// SD card logger: writes continuous CSV (1 Hz), event CSV, and daily summary CSV.
// Runs entirely from task_comms (Core 0) — SD writes block for ~5–50 ms and
// must never run in task_realtime (Core 1).
//
// File layout:
//   /logs/S<NNNN>_continuous.csv  — new file each boot (session counter in /bootcount.txt)
//   /logs/events.csv              — appended across boots
//   /logs/daily_summary.csv       — appended across boots
//
// Without DS3231, timestamps are uptime-based ("0000-00-00T HH:MM:SS").
// Daily rotation activates once rtc_date_changed() returns true.
#include <Arduino.h>
#include <SPI.h>
#include <SD.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "sd_card_logger.h"
#include "rtc_time_manager.h"
#include "pins_config.h"
#include "config.h"

static sd_log_status_t s_status  = SD_LOG_NO_CARD;
static uint32_t        s_size_mb = 0;
static File            s_cont_file;
static File            s_evt_file;
static SPIClass        s_spi(FSPI);

struct SdBusConfig {
    const char* label;
    int sck;
    int miso;
    int mosi;
    int cs;
    uint32_t hz;
};

static const SdBusConfig kSdBusConfigs[] = {
    {"A400", PIN_SD_SCK, PIN_SD_MISO, PIN_SD_MOSI, PIN_SD_CS,  400000UL},
    {"A4M",  PIN_SD_SCK, PIN_SD_MISO, PIN_SD_MOSI, PIN_SD_CS, 4000000UL},
    {"A10M", PIN_SD_SCK, PIN_SD_MISO, PIN_SD_MOSI, PIN_SD_CS, CFG_SD_SPEED_HZ},
    // Fallback for modules/wiring where DI/DO labels were interpreted the opposite way.
    {"B400", PIN_SD_SCK, PIN_SD_MOSI, PIN_SD_MISO, PIN_SD_CS,  400000UL},
    {"B4M",  PIN_SD_SCK, PIN_SD_MOSI, PIN_SD_MISO, PIN_SD_CS, 4000000UL},
};

static char s_bus_label[8] = "-";

// ---------------------------------------------------------------------------
static const char* status_str(status_t s) {
    switch (s) {
        case ST_WARNING:    return "WARNING";
        case ST_DANGER:     return "DANGER";
        case ST_SENSOR_ERR: return "SENSOR_ERR";
        default:            return "NORMAL";
    }
}

static const char* event_type_str(const event_t* ev) {
    bool roll_over  = fabsf(ev->max_roll)  >= ev->roll_thr;
    bool pitch_over = fabsf(ev->max_pitch) >= ev->pitch_thr;
    bool danger     = ev->status == ST_DANGER;

    if (roll_over && pitch_over)
        return danger ? "ROLL+PITCH_DANGER"  : "ROLL+PITCH_WARNING";
    if (pitch_over)
        return danger ? "PITCH_DANGER"       : "PITCH_WARNING";
    return danger     ? "ROLL_DANGER"        : "ROLL_WARNING";
}

// Produce "0000-00-00THH:MM:SS" from a millis() value
static void ms_to_iso(uint32_t ms, char* buf, size_t len) {
    uint32_t s   = ms / 1000;
    uint32_t h   = s / 3600;
    uint32_t min = (s % 3600) / 60;
    uint32_t sec = s % 60;
    snprintf(buf, len, "0000-00-00T%02lu:%02lu:%02lu",
             (unsigned long)h, (unsigned long)min, (unsigned long)sec);
}

// ---------------------------------------------------------------------------
static uint32_t read_session_counter(void) {
    if (!SD.exists("/bootcount.txt")) return 0;
    File f = SD.open("/bootcount.txt", FILE_READ);
    if (!f) return 0;
    uint32_t n = 0;
    // read up to 10 ASCII digits
    char buf[12] = {};
    int  i = 0;
    while (f.available() && i < 10) {
        char c = (char)f.read();
        if (c >= '0' && c <= '9') buf[i++] = c;
        else break;
    }
    f.close();
    n = (uint32_t)atol(buf);
    return n;
}

static void write_session_counter(uint32_t n) {
    File f = SD.open("/bootcount.txt", FILE_WRITE);
    if (!f) return;
    char buf[12];
    snprintf(buf, sizeof(buf), "%lu", (unsigned long)n);
    f.print(buf);
    f.close();
}

static bool begin_sd_with_config(const SdBusConfig& cfg) {
    SD.end();
    delay(20);
    s_spi.end();
    delay(20);

    pinMode(cfg.cs, OUTPUT);
    digitalWrite(cfg.cs, HIGH);
    s_spi.begin(cfg.sck, cfg.miso, cfg.mosi, cfg.cs);
    delay(20);

    Serial.printf("[sd] Try %s sck=%d mosi=%d miso=%d cs=%d hz=%lu\n",
                  cfg.label, cfg.sck, cfg.mosi, cfg.miso, cfg.cs,
                  (unsigned long)cfg.hz);
    bool ok = SD.begin(cfg.cs, s_spi, cfg.hz);
    if (ok) {
        strncpy(s_bus_label, cfg.label, sizeof(s_bus_label) - 1);
        s_bus_label[sizeof(s_bus_label) - 1] = '\0';
    }
    return ok;
}

// ---------------------------------------------------------------------------
bool sd_init(void) {
    bool mounted = false;
    for (size_t i = 0; i < sizeof(kSdBusConfigs) / sizeof(kSdBusConfigs[0]); i++) {
        if (begin_sd_with_config(kSdBusConfigs[i])) {
            mounted = true;
            break;
        }
    }

    if (!mounted || SD.cardType() == CARD_NONE) {
        s_status = SD_LOG_NO_CARD;
        Serial.println("[sd] No card or mount failed");
        return false;
    }

    if (!SD.exists("/logs")) SD.mkdir("/logs");
    s_size_mb = (uint32_t)(SD.cardSize() / (1024ULL * 1024ULL));

    // Session counter → unique filename per boot
    uint32_t session = read_session_counter() + 1;
    write_session_counter(session);

    char cont_path[32];
    snprintf(cont_path, sizeof(cont_path), "/logs/S%04lu_cont.csv",
             (unsigned long)session);

    bool cont_new = !SD.exists(cont_path);
    s_cont_file = SD.open(cont_path, FILE_APPEND);
    if (!s_cont_file) {
        s_status = SD_LOG_ERR;
        Serial.printf("[sd] Cannot open %s\n", cont_path);
        return false;
    }
    if (cont_new) {
        s_cont_file.println(
            "timestamp,date,time,"
            "roll_deg,pitch_deg,"
            "roll_rate_dps,pitch_rate_dps,"
            "accel_x_g,accel_y_g,accel_z_g,"
            "roll_period_sec,pitch_period_sec,"
            "status,event_id");
        s_cont_file.flush();
    }

    bool evt_new = !SD.exists("/logs/events.csv");
    s_evt_file = SD.open("/logs/events.csv", FILE_APPEND);
    if (!s_evt_file) {
        s_status = SD_LOG_ERR;
        Serial.println("[sd] Cannot open events.csv");
        s_cont_file.close();
        return false;
    }
    if (evt_new) {
        s_evt_file.println(
            "event_id,start_timestamp,end_timestamp,"
            "max_roll_deg,max_pitch_deg,"
            "roll_threshold_deg,pitch_threshold_deg,"
            "event_duration_sec,event_type,status");
        s_evt_file.flush();
    }

    s_status = SD_LOG_OK;
    Serial.printf("[sd] Session %lu — bus=%s logging to %s\n",
                  (unsigned long)session, s_bus_label, cont_path);
    return true;
}

// ---------------------------------------------------------------------------
sd_log_status_t sd_get_status(void)  { return s_status; }
uint32_t        sd_card_size_mb(void) { return s_size_mb; }

// ---------------------------------------------------------------------------
void sd_log_continuous(const attitude_t* att, const imu_raw_t* raw,
                        const period_t* per, status_t st,
                        uint32_t active_event_id) {
    if (s_status != SD_LOG_OK || !s_cont_file) return;

    timestamp_t ts;
    rtc_now(&ts);

    char line[128];
    snprintf(line, sizeof(line),
             "%s,%s,%s,"
             "%.2f,%.2f,"
             "%.2f,%.2f,"
             "%.4f,%.4f,%.4f,"
             "%.2f,%.2f,"
             "%s,%lu",
             ts.iso, ts.date, ts.time_str,
             att->roll_deg, att->pitch_deg,
             att->roll_rate_dps, att->pitch_rate_dps,
             raw->ax, raw->ay, raw->az,
             per->roll_period_s, per->pitch_period_s,
             status_str(st),
             (unsigned long)active_event_id);

    s_cont_file.println(line);
    s_cont_file.flush();
}

// ---------------------------------------------------------------------------
void sd_log_event(const event_t* ev) {
    if (s_status != SD_LOG_OK || !s_evt_file) return;

    char start_ts[24], end_ts[24];
    ms_to_iso(ev->start_ms, start_ts, sizeof(start_ts));
    ms_to_iso(ev->end_ms,   end_ts,   sizeof(end_ts));

    float dur_s = (ev->end_ms - ev->start_ms) * 0.001f;

    char line[192];
    snprintf(line, sizeof(line),
             "%lu,%s,%s,"
             "%.2f,%.2f,"
             "%.1f,%.1f,"
             "%.1f,%s,%s",
             (unsigned long)ev->event_id,
             start_ts, end_ts,
             ev->max_roll, ev->max_pitch,
             ev->roll_thr, ev->pitch_thr,
             dur_s,
             event_type_str(ev),
             status_str(ev->status));

    s_evt_file.println(line);
    s_evt_file.flush();

    Serial.printf("[sd] Event #%lu logged (%.1f s)\n",
                  (unsigned long)ev->event_id, dur_s);
}

// ---------------------------------------------------------------------------
void sd_log_summary(const daily_summary_t* sum) {
    if (s_status != SD_LOG_OK) return;

    bool sum_new = !SD.exists("/logs/daily_summary.csv");
    File f = SD.open("/logs/daily_summary.csv", FILE_APPEND);
    if (!f) return;

    if (sum_new) {
        f.println(
            "date,total_runtime_min,"
            "max_roll_deg,max_pitch_deg,"
            "avg_roll_deg,avg_pitch_deg,"
            "max_roll_period_sec,max_pitch_period_sec,"
            "total_warning_events,total_danger_events,"
            "sd_status,battery_min_v,battery_max_v");
    }

    char line[192];
    snprintf(line, sizeof(line),
             "%s,%lu,"
             "%.2f,%.2f,"
             "%.2f,%.2f,"
             "%.2f,%.2f,"
             "%u,%u,"
             "OK,%.2f,%.2f",
             sum->date,
             (unsigned long)sum->total_runtime_min,
             sum->max_roll_deg, sum->max_pitch_deg,
             sum->avg_roll_deg, sum->avg_pitch_deg,
             sum->max_roll_period_sec, sum->max_pitch_period_sec,
             sum->total_warning_events, sum->total_danger_events,
             sum->battery_min_v, sum->battery_max_v);

    f.println(line);
    f.flush();
    f.close();

    Serial.printf("[sd] Daily summary written: %s\n", sum->date);
}

// ---------------------------------------------------------------------------
void sd_flush_close(void) {
    if (s_cont_file) { s_cont_file.flush(); s_cont_file.close(); }
    if (s_evt_file)  { s_evt_file.flush();  s_evt_file.close(); }
    s_status = SD_LOG_NO_CARD;
}
