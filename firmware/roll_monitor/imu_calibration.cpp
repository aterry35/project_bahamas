#include <Arduino.h>
#include <Preferences.h>
#include <string.h>
#include "imu_calibration.h"
#include "sensor_driver.h"
#include "config.h"

static const char* kCalNamespace = "rollmon_cal";
static const uint32_t kCalMagic = 0x524D434CUL; // RMCL

void cal_default(cal_t* c) {
    memset(c, 0, sizeof(*c));
    c->accel_scale[0] = 1.0f;
    c->accel_scale[1] = 1.0f;
    c->accel_scale[2] = 1.0f;
    c->crc = kCalMagic;
}

bool cal_gyro_bias(cal_t* c) {
    const int N = CFG_GYRO_CAL_SAMPLES;
    double sum_gx = 0, sum_gy = 0, sum_gz = 0;
    int ok_count = 0;

    for (int i = 0; i < N; i++) {
        imu_raw_t raw;
        if (imu_read(&raw)) {
            sum_gx += raw.gx;
            sum_gy += raw.gy;
            sum_gz += raw.gz;
            ok_count++;
        }
        delay(10); // 100 Hz
    }

    if (ok_count < N / 2) return false;

    c->gyro_bias[0] = (float)(sum_gx / ok_count);
    c->gyro_bias[1] = (float)(sum_gy / ok_count);
    c->gyro_bias[2] = (float)(sum_gz / ok_count);
    return true;
}

void cal_apply(imu_raw_t* io, const cal_t* c) {
    io->gx -= c->gyro_bias[0];
    io->gy -= c->gyro_bias[1];
    io->gz -= c->gyro_bias[2];
    io->ax  = (io->ax - c->accel_bias[0]) * c->accel_scale[0];
    io->ay  = (io->ay - c->accel_bias[1]) * c->accel_scale[1];
    io->az  = (io->az - c->accel_bias[2]) * c->accel_scale[2];
}

bool cal_zero_now(const attitude_t* now, cal_t* c) {
    c->zero_roll_deg  += now->roll_deg;
    c->zero_pitch_deg += now->pitch_deg;
    c->crc = kCalMagic;
    return true;
}

bool cal_load(cal_t* c) {
    cal_default(c);

    Preferences prefs;
    if (!prefs.begin(kCalNamespace, true)) {
        Serial.println("[cal] NVS open failed, using defaults");
        return false;
    }

    bool ok = false;
    if (prefs.getBytesLength("cal") == sizeof(cal_t)) {
        cal_t stored;
        prefs.getBytes("cal", &stored, sizeof(stored));
        if (stored.crc == kCalMagic &&
            stored.accel_scale[0] > 0.1f && stored.accel_scale[0] < 10.0f &&
            stored.accel_scale[1] > 0.1f && stored.accel_scale[1] < 10.0f &&
            stored.accel_scale[2] > 0.1f && stored.accel_scale[2] < 10.0f) {
            *c = stored;
            ok = true;
        }
    }
    prefs.end();

    Serial.printf("[cal] Load %s\n", ok ? "OK" : "defaults");
    return ok;
}

bool cal_save(const cal_t* c) {
    cal_t copy = *c;
    copy.crc = kCalMagic;

    Preferences prefs;
    if (!prefs.begin(kCalNamespace, false)) {
        Serial.println("[cal] NVS open failed, calibration not saved");
        return false;
    }

    bool ok = prefs.putBytes("cal", &copy, sizeof(copy)) == sizeof(copy);
    prefs.end();
    Serial.printf("[cal] Save %s\n", ok ? "OK" : "FAILED");
    return ok;
}
