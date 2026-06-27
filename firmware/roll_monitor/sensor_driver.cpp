// MPU-6050 driver — raw Wire register access, lifted from mpu6050_oled_encoder_test.ino
#include <Arduino.h>
#include <Wire.h>
#include "sensor_driver.h"
#include "pins_config.h"

// MPU-6050 register map
#define MPU_REG_SMPLRT_DIV   0x19
#define MPU_REG_CONFIG       0x1A
#define MPU_REG_GYRO_CONFIG  0x1B
#define MPU_REG_ACCEL_CONFIG 0x1C
#define MPU_REG_ACCEL_XOUT_H 0x3B
#define MPU_REG_PWR_MGMT_1   0x6B
#define MPU_REG_WHO_AM_I     0x75

// Scale factors for ±2 g / ±250 dps (ACCEL_CONFIG=0x00 / GYRO_CONFIG=0x00)
#define MPU_ACCEL_SCALE  16384.0f
#define MPU_GYRO_SCALE   131.0f

static uint8_t s_addr   = MPU_I2C_ADDR;
static bool    s_ok     = false;

static bool s_write_reg(uint8_t addr, uint8_t reg, uint8_t val) {
    Wire.beginTransmission(addr);
    Wire.write(reg);
    Wire.write(val);
    return Wire.endTransmission() == 0;
}

static bool s_read_regs(uint8_t addr, uint8_t reg, uint8_t* buf, size_t len) {
    Wire.beginTransmission(addr);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) return false;
    size_t got = Wire.requestFrom((int)addr, (int)len, (int)true);
    if (got != len) {
        while (Wire.available()) Wire.read();
        return false;
    }
    for (size_t i = 0; i < len; i++) buf[i] = Wire.read();
    return true;
}

static bool s_init_at(uint8_t addr) {
    uint8_t who = 0;
    if (!s_read_regs(addr, MPU_REG_WHO_AM_I, &who, 1)) return false;

    bool ok = true;
    ok &= s_write_reg(addr, MPU_REG_PWR_MGMT_1,   0x00); // wake, internal osc
    delay(100);
    ok &= s_write_reg(addr, MPU_REG_SMPLRT_DIV,   0x07); // 1 kHz/(7+1) = 125 Hz
    ok &= s_write_reg(addr, MPU_REG_CONFIG,        0x03); // DLPF ~44 Hz
    ok &= s_write_reg(addr, MPU_REG_GYRO_CONFIG,   0x00); // ±250 dps
    ok &= s_write_reg(addr, MPU_REG_ACCEL_CONFIG,  0x00); // ±2 g

    Serial.printf("IMU 0x%02X WHO_AM_I=0x%02X init=%s\n", addr, who, ok ? "OK" : "FAIL");
    return ok;
}

bool imu_init(void) {
    s_ok = false;
    if (s_init_at(MPU_I2C_ADDR)) {
        s_addr = MPU_I2C_ADDR;
        s_ok   = true;
    } else if (s_init_at(MPU_I2C_ADDR_ALT)) {
        s_addr = MPU_I2C_ADDR_ALT;
        s_ok   = true;
    }
    return s_ok;
}

bool imu_read(imu_raw_t* out) {
    if (!s_ok) { out->ok = false; return false; }

    uint8_t data[14];
    if (!s_read_regs(s_addr, MPU_REG_ACCEL_XOUT_H, data, sizeof(data))) {
        out->ok = false;
        return false;
    }

    int16_t axR = (int16_t)((data[0]  << 8) | data[1]);
    int16_t ayR = (int16_t)((data[2]  << 8) | data[3]);
    int16_t azR = (int16_t)((data[4]  << 8) | data[5]);
    // data[6:7] = temperature — not used
    int16_t gxR = (int16_t)((data[8]  << 8) | data[9]);
    int16_t gyR = (int16_t)((data[10] << 8) | data[11]);
    int16_t gzR = (int16_t)((data[12] << 8) | data[13]);

    out->ax   = axR / MPU_ACCEL_SCALE;
    out->ay   = ayR / MPU_ACCEL_SCALE;
    out->az   = azR / MPU_ACCEL_SCALE;
    out->gx   = gxR / MPU_GYRO_SCALE;
    out->gy   = gyR / MPU_GYRO_SCALE;
    out->gz   = gzR / MPU_GYRO_SCALE;
    out->t_ms = millis();
    out->ok   = true;
    return true;
}

bool imu_present(void) { return s_ok; }

bool imu_recover(void) {
    Wire.end();
    delay(50);
    Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
    Wire.setClock(I2C_CLOCK_HZ);
    Wire.setTimeOut(50);
    delay(50);
    return imu_init();
}
