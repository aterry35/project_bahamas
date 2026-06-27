/*
 * ESP32-S3 MPU-6050 + I2C OLED + EC11 encoder/button + SD card
 * + status LEDs + buzzer test.
 *
 * Wiring from OLED_IMU_Encoder_Connections_ESP32S3:
 *   OLED SDA      -> GPIO11
 *   OLED SCL      -> GPIO12
 *   OLED VCC/GND  -> 3V3/GND
 *
 *   MPU-6050 SDA  -> GPIO11
 *   MPU-6050 SCL  -> GPIO12
 *   MPU-6050 VCC  -> 3V3
 *   MPU-6050 GND  -> GND
 *   MPU-6050 AD0  -> GND  (address 0x68)
 *   MPU-6050 INT  -> not connected
 *
 *   TRA / encoder A   -> GPIO4
 *   TRB / encoder B   -> GPIO5
 *   PSH / knob switch -> GPIO6
 *   KEY0 button       -> GPIO7
 *
 *   microSD SCK / CLK  -> GPIO13
 *   microSD MOSI / DI  -> GPIO14
 *   microSD MISO / DO  -> GPIO15
 *   microSD CS / SS    -> GPIO10
 *   microSD VCC/GND    -> 5V/GND for level-shifter modules
 *
 *   Green LED NORMAL    -> GPIO38 -> 330R -> LED anode, cathode -> GND
 *   Yellow LED WARNING  -> GPIO39 -> 330R -> LED anode, cathode -> GND
 *   Red LED DANGER      -> GPIO40 -> 330R -> LED anode, cathode -> GND
 *   Buzzer SIG / I-O    -> GPIO41  (active-high module or transistor driver)
 *
 * Expected:
 *   I2C scan should find 0x3C (OLED) and 0x68 or 0x69 (MPU-6050).
 *   OLED should show output-test phase, accel, roll/pitch, SD write/read
 *   result, encoder count, and button states.
 */

#include <Arduino.h>
#include <SD.h>
#include <SPI.h>
#include <Wire.h>
#include <U8g2lib.h>
#include <math.h>

#define I2C_SDA 11
#define I2C_SCL 12
#define I2C_CLOCK_HZ 50000

#define OLED_ADDR 0x3C
#define MPU_ADDR_PRIMARY 0x68
#define MPU_ADDR_ALT     0x69

#define ENC_A   4
#define ENC_B   5
#define ENC_SW  6
#define KEY0    7

#define SD_CS   10
#define SD_SCK  13
#define SD_MOSI 14
#define SD_MISO 15
#define SD_TEST_FILE "/sd_test.csv"

#define LED_GREEN  38
#define LED_YELLOW 39
#define LED_RED    40
#define BUZZER_PIN 41

#define OUTPUT_TEST_STEP_MS 3000

#define MPU_REG_SMPLRT_DIV   0x19
#define MPU_REG_CONFIG       0x1A
#define MPU_REG_GYRO_CONFIG  0x1B
#define MPU_REG_ACCEL_CONFIG 0x1C
#define MPU_REG_ACCEL_XOUT_H 0x3B
#define MPU_REG_PWR_MGMT_1   0x6B
#define MPU_REG_WHO_AM_I     0x75

U8G2_SSD1306_128X64_NONAME_F_HW_I2C oled_ssd1306(
    U8G2_R0, U8X8_PIN_NONE, I2C_SCL, I2C_SDA);
U8G2_SH1106_128X64_NONAME_F_HW_I2C oled_sh1106(
    U8G2_R0, U8X8_PIN_NONE, I2C_SCL, I2C_SDA);
U8G2_SSD1309_128X64_NONAME0_F_HW_I2C oled_ssd1309(
    U8G2_R0, U8X8_PIN_NONE, I2C_SCL, I2C_SDA);

U8G2 *drivers[] = {
    &oled_ssd1306,
    &oled_sh1106,
    &oled_ssd1309,
};

const char *driverLabels[] = {
    "SSD1306",
    "SH1106",
    "SSD1309",
};

const int driverCount = sizeof(drivers) / sizeof(drivers[0]);

struct ImuSample {
  int16_t axRaw = 0;
  int16_t ayRaw = 0;
  int16_t azRaw = 0;
  int16_t gxRaw = 0;
  int16_t gyRaw = 0;
  int16_t gzRaw = 0;
  float axG = 0;
  float ayG = 0;
  float azG = 0;
  float gxDps = 0;
  float gyDps = 0;
  float gzDps = 0;
  float rollDeg = 0;
  float pitchDeg = 0;
  float tempC = 0;
};

struct SdTestStatus {
  bool initOk = false;
  bool writeOk = false;
  bool readOk = false;
  uint8_t cardType = CARD_NONE;
  uint32_t sizeMB = 0;
  uint32_t testCount = 0;
  uint32_t freqKHz = 0;
  int sck = SD_SCK;
  int mosi = SD_MOSI;
  int miso = SD_MISO;
  int cs = SD_CS;
  char error[12] = "NOTRUN";
  char bus[10] = "-";
  char token[24] = "-";
};

struct SdBusConfig {
  const char *label;
  int sck;
  int miso;
  int mosi;
  int cs;
  uint32_t hz;
};

struct OutputTestStatus {
  const char *label = "N";
  const char *buzzerMode = "OFF";
  bool green = false;
  bool yellow = false;
  bool red = false;
  bool buzzer = false;
  uint8_t mode = 0;
};

SdBusConfig sdBusConfigs[] = {
    {"A400", SD_SCK, SD_MISO, SD_MOSI, SD_CS, 400000},
    {"A4M",  SD_SCK, SD_MISO, SD_MOSI, SD_CS, 4000000},
    {"A10M", SD_SCK, SD_MISO, SD_MOSI, SD_CS, 10000000},
    // Fallback for modules/wires where DI/DO were interpreted the opposite way.
    {"B400", SD_SCK, SD_MOSI, SD_MISO, SD_CS, 400000},
    {"B4M",  SD_SCK, SD_MOSI, SD_MISO, SD_CS, 4000000},
};

uint8_t foundAddrs[8];
uint8_t foundCount = 0;
bool mpuPresent = false;
uint8_t activeMpuAddr = MPU_ADDR_PRIMARY;
uint8_t mpuWhoAmI = 0;
char mpuError[8] = "ADDR";
uint32_t mpuReadOk = 0;
uint32_t mpuReadFail = 0;
ImuSample imu;
SdTestStatus sdStatus;
OutputTestStatus outputStatus;
SPIClass sdSpi(FSPI);

int activeDriver = 0;
uint32_t lastDriverSwitchMs = 0;
uint32_t lastDrawMs = 0;
uint32_t lastImuReadMs = 0;
uint32_t lastSerialMs = 0;
uint32_t lastMpuRetryMs = 0;
uint32_t lastScanMs = 0;
uint8_t lastAnnouncedOutputMode = 255;
bool sdRetestRequested = false;

long encoderCount = 0;
int lastA = HIGH;
bool lastPsh = false;
bool lastKey = false;
uint32_t pshPressCount = 0;
uint32_t keyPressCount = 0;
uint32_t lastPshEdgeMs = 0;
uint32_t lastKeyEdgeMs = 0;

bool i2cWriteReg(uint8_t addr, uint8_t reg, uint8_t value) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

bool i2cReadRegs(uint8_t addr, uint8_t reg, uint8_t *buffer, size_t len) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) {
    return false;
  }

  size_t got = Wire.requestFrom((int)addr, (int)len, (int)true);
  if (got != len) {
    while (Wire.available()) {
      Wire.read();
    }
    return false;
  }

  for (size_t i = 0; i < len; i++) {
    buffer[i] = Wire.read();
  }
  return true;
}

bool i2cReadReg(uint8_t addr, uint8_t reg, uint8_t &value) {
  return i2cReadRegs(addr, reg, &value, 1);
}

void setSdError(const char *error) {
  strncpy(sdStatus.error, error, sizeof(sdStatus.error) - 1);
  sdStatus.error[sizeof(sdStatus.error) - 1] = '\0';
}

void setSdBus(const SdBusConfig &cfg) {
  strncpy(sdStatus.bus, cfg.label, sizeof(sdStatus.bus) - 1);
  sdStatus.bus[sizeof(sdStatus.bus) - 1] = '\0';
  sdStatus.freqKHz = cfg.hz / 1000;
  sdStatus.sck = cfg.sck;
  sdStatus.miso = cfg.miso;
  sdStatus.mosi = cfg.mosi;
  sdStatus.cs = cfg.cs;
}

const char *cardTypeName(uint8_t type) {
  switch (type) {
    case CARD_MMC: return "MMC";
    case CARD_SD: return "SD";
    case CARD_SDHC: return "SDHC";
    default: return "NONE";
  }
}

void setBuzzerActiveLow(bool on) {
  // Active-low buzzer module: HIGH = silent, LOW = sounding.
  digitalWrite(BUZZER_PIN, on ? LOW : HIGH);
  outputStatus.buzzer = on;
  outputStatus.buzzerMode = on ? "ALOW" : "OFF";
}

void setOutputs(bool green, bool yellow, bool red) {
  outputStatus.green = green;
  outputStatus.yellow = yellow;
  outputStatus.red = red;

  digitalWrite(LED_GREEN, green ? HIGH : LOW);
  digitalWrite(LED_YELLOW, yellow ? HIGH : LOW);
  digitalWrite(LED_RED, red ? HIGH : LOW);
}

void updateOutputTest(uint32_t now) {
  uint8_t mode = (now / OUTPUT_TEST_STEP_MS) % 3;
  uint32_t phaseMs = now % OUTPUT_TEST_STEP_MS;
  outputStatus.mode = mode;

  switch (mode) {
    case 0:
      outputStatus.label = "NORMAL";
      setOutputs(true, false, false);
      setBuzzerActiveLow(false);
      break;
    case 1:
      outputStatus.label = "WARNING";
      setOutputs(false, true, false);
      setBuzzerActiveLow(phaseMs < 700);
      break;
    default:
      outputStatus.label = "DANGER";
      setOutputs(false, false, (now / 250) % 2 == 0);
      setBuzzerActiveLow((now / 200) % 2 == 0);
      break;
  }

  if (mode != lastAnnouncedOutputMode) {
    lastAnnouncedOutputMode = mode;
    Serial.printf("Output test: %s  buzzer=%s G=%d Y=%d R=%d B=%d\n",
                  outputStatus.label,
                  outputStatus.buzzerMode,
                  outputStatus.green,
                  outputStatus.yellow,
                  outputStatus.red,
                  outputStatus.buzzer);
  }
}

void runStartupOutputSweep() {
  setOutputs(true, false, false);
  delay(180);
  setOutputs(false, true, false);
  delay(180);
  setOutputs(false, false, true);
  delay(180);
  setBuzzerActiveLow(true);
  delay(500);
  setBuzzerActiveLow(false);
  setOutputs(false, false, false);
}

bool readBackToken(const char *token) {
  File file = SD.open(SD_TEST_FILE, FILE_READ);
  if (!file) {
    return false;
  }

  size_t size = file.size();
  if (size > 512) {
    file.seek(size - 512);
  }

  String tail;
  while (file.available()) {
    tail += (char)file.read();
  }
  file.close();

  return tail.indexOf(token) >= 0;
}

bool beginSdWithConfig(const SdBusConfig &cfg) {
  SD.end();
  delay(20);
  sdSpi.end();
  delay(20);

  setSdBus(cfg);
  pinMode(cfg.cs, OUTPUT);
  digitalWrite(cfg.cs, HIGH);
  sdSpi.begin(cfg.sck, cfg.miso, cfg.mosi, cfg.cs);
  delay(20);

  return SD.begin(cfg.cs, sdSpi, cfg.hz);
}

void runSdTest() {
  sdStatus.initOk = false;
  sdStatus.writeOk = false;
  sdStatus.readOk = false;
  sdStatus.cardType = CARD_NONE;
  sdStatus.sizeMB = 0;
  sdStatus.freqKHz = 0;
  sdStatus.testCount++;
  setSdError("INIT");
  strncpy(sdStatus.bus, "TRY", sizeof(sdStatus.bus) - 1);

  snprintf(sdStatus.token, sizeof(sdStatus.token), "T%lu-%lu",
           (unsigned long)sdStatus.testCount, (unsigned long)millis());

  bool mounted = false;
  for (size_t i = 0; i < sizeof(sdBusConfigs) / sizeof(sdBusConfigs[0]); i++) {
    if (beginSdWithConfig(sdBusConfigs[i])) {
      mounted = true;
      break;
    }
  }

  if (!mounted) {
    Serial.println("SD init failed on all configured SPI pin/frequency attempts");
    return;
  }

  sdStatus.cardType = SD.cardType();
  if (sdStatus.cardType == CARD_NONE) {
    setSdError("NOCRD");
    Serial.println("SD card type is CARD_NONE");
    return;
  }

  sdStatus.initOk = true;
  sdStatus.sizeMB = (uint32_t)(SD.cardSize() / (1024ULL * 1024ULL));

  File file = SD.open(SD_TEST_FILE, FILE_APPEND);
  if (!file) {
    setSdError("OPEN");
    Serial.println("SD open for append failed");
    return;
  }

  file.print(millis());
  file.print(',');
  file.print(sdStatus.testCount);
  file.print(',');
  file.print(sdStatus.token);
  file.print(',');
  file.print("esp32s3_sd_test");
  file.println();
  file.flush();
  file.close();
  sdStatus.writeOk = true;

  if (!readBackToken(sdStatus.token)) {
    setSdError("READ");
    Serial.println("SD readback failed");
    return;
  }

  sdStatus.readOk = true;
  setSdError("OK");
  Serial.printf("SD OK bus=%s sck=%d mosi=%d miso=%d cs=%d freq=%lukHz type=%s size=%luMB token=%s\n",
                sdStatus.bus,
                sdStatus.sck,
                sdStatus.mosi,
                sdStatus.miso,
                sdStatus.cs,
                (unsigned long)sdStatus.freqKHz,
                cardTypeName(sdStatus.cardType),
                (unsigned long)sdStatus.sizeMB,
                sdStatus.token);
}

void scanI2cBus() {
  foundCount = 0;

  Serial.println("I2C scan on SDA=GPIO11 SCL=GPIO12");
  for (uint8_t addr = 1; addr < 127; addr++) {
    Wire.beginTransmission(addr);
    uint8_t err = Wire.endTransmission();
    if (err == 0) {
      if (foundCount < sizeof(foundAddrs)) {
        foundAddrs[foundCount] = addr;
      }
      foundCount++;
      Serial.printf("  found 0x%02X\n", addr);
    }
    delay(2);
  }

  if (foundCount == 0) {
    Serial.println("  no I2C devices found");
  }
}

bool addressSeenInScan(uint8_t addr) {
  uint8_t shown = min<uint8_t>(foundCount, sizeof(foundAddrs));
  for (uint8_t i = 0; i < shown; i++) {
    if (foundAddrs[i] == addr) {
      return true;
    }
  }
  return false;
}

bool initMpuAt(uint8_t addr) {
  uint8_t who = 0;
  if (!i2cReadReg(addr, MPU_REG_WHO_AM_I, who)) {
    return false;
  }

  activeMpuAddr = addr;
  mpuWhoAmI = who;

  bool ok = true;
  ok &= i2cWriteReg(addr, MPU_REG_PWR_MGMT_1, 0x00);   // wake, internal oscillator
  delay(100);
  ok &= i2cWriteReg(addr, MPU_REG_SMPLRT_DIV, 0x07);   // 1 kHz / (7+1) = 125 Hz
  ok &= i2cWriteReg(addr, MPU_REG_CONFIG, 0x03);       // DLPF ~44 Hz
  ok &= i2cWriteReg(addr, MPU_REG_GYRO_CONFIG, 0x00);  // +/-250 dps
  ok &= i2cWriteReg(addr, MPU_REG_ACCEL_CONFIG, 0x00); // +/-2 g

  return ok;
}

bool initMpu6050() {
  mpuPresent = false;
  mpuWhoAmI = 0;
  strncpy(mpuError, "ADDR", sizeof(mpuError));

  if (!addressSeenInScan(MPU_ADDR_PRIMARY) && !addressSeenInScan(MPU_ADDR_ALT)) {
    Serial.println("MPU not found in I2C scan at 0x68 or 0x69");
    return false;
  }

  bool ok = initMpuAt(MPU_ADDR_PRIMARY);
  if (!ok) {
    ok = initMpuAt(MPU_ADDR_ALT);
  }

  if (!ok) {
    strncpy(mpuError, "INIT", sizeof(mpuError));
    Serial.println("MPU address seen, but init failed");
    return false;
  }

  strncpy(mpuError, "OK", sizeof(mpuError));
  mpuPresent = ok;
  Serial.printf("MPU init OK, addr=0x%02X WHO_AM_I=0x%02X\n", activeMpuAddr, mpuWhoAmI);
  return ok;
}

bool readMpu6050(ImuSample &out) {
  uint8_t data[14];
  if (!i2cReadRegs(activeMpuAddr, MPU_REG_ACCEL_XOUT_H, data, sizeof(data))) {
    strncpy(mpuError, "READ", sizeof(mpuError));
    mpuReadFail++;
    return false;
  }

  out.axRaw = (int16_t)((data[0] << 8) | data[1]);
  out.ayRaw = (int16_t)((data[2] << 8) | data[3]);
  out.azRaw = (int16_t)((data[4] << 8) | data[5]);
  int16_t tempRaw = (int16_t)((data[6] << 8) | data[7]);
  out.gxRaw = (int16_t)((data[8] << 8) | data[9]);
  out.gyRaw = (int16_t)((data[10] << 8) | data[11]);
  out.gzRaw = (int16_t)((data[12] << 8) | data[13]);

  out.axG = out.axRaw / 16384.0f;
  out.ayG = out.ayRaw / 16384.0f;
  out.azG = out.azRaw / 16384.0f;
  out.gxDps = out.gxRaw / 131.0f;
  out.gyDps = out.gyRaw / 131.0f;
  out.gzDps = out.gzRaw / 131.0f;
  out.tempC = (tempRaw / 340.0f) + 36.53f;

  out.rollDeg = atan2f(out.ayG, out.azG) * 180.0f / PI;
  out.pitchDeg = atan2f(-out.axG, sqrtf(out.ayG * out.ayG + out.azG * out.azG)) * 180.0f / PI;

  strncpy(mpuError, "OK", sizeof(mpuError));
  mpuReadOk++;
  return true;
}

void beginActiveDisplay() {
  U8G2 *display = drivers[activeDriver];
  display->setBusClock(I2C_CLOCK_HZ);
  display->begin();
  display->setContrast(255);
  display->clearBuffer();
  display->sendBuffer();

  Serial.printf("OLED driver: %s\n", driverLabels[activeDriver]);
}

void readEncoder() {
  int a = digitalRead(ENC_A);
  if (a != lastA) {
    if (a == LOW) {
      if (digitalRead(ENC_B) == HIGH) {
        encoderCount++;
      } else {
        encoderCount--;
      }
    }
    lastA = a;
  }
}

void readButtons() {
  bool psh = digitalRead(ENC_SW) == LOW;
  bool key = digitalRead(KEY0) == LOW;
  uint32_t now = millis();

  if (psh != lastPsh && now - lastPshEdgeMs > 30) {
    lastPshEdgeMs = now;
    lastPsh = psh;
    if (psh) {
      pshPressCount++;
      sdRetestRequested = true;
    }
  }

  if (key != lastKey && now - lastKeyEdgeMs > 30) {
    lastKeyEdgeMs = now;
    lastKey = key;
    if (key) {
      keyPressCount++;
      sdRetestRequested = true;
    }
  }
}

void formatI2cAddrs(char *out, size_t outLen) {
  if (foundCount == 0) {
    snprintf(out, outLen, "I2C:none");
    return;
  }

  size_t used = snprintf(out, outLen, "I2C:");
  uint8_t shown = min<uint8_t>(foundCount, sizeof(foundAddrs));
  for (uint8_t i = 0; i < shown && used < outLen; i++) {
    used += snprintf(out + used, outLen - used, " %02X", foundAddrs[i]);
  }
}

void drawDisplay() {
  U8G2 *display = drivers[activeDriver];
  char line[40];
  char addrLine[32];
  formatI2cAddrs(addrLine, sizeof(addrLine));

  display->clearBuffer();
  display->setFont(u8g2_font_5x7_tf);

  snprintf(line, sizeof(line), "%s %s B%d",
           outputStatus.label,
           outputStatus.buzzerMode,
           outputStatus.buzzer);
  display->drawStr(0, 7, line);

  snprintf(line, sizeof(line), "G%d Y%d R%d",
           outputStatus.green,
           outputStatus.yellow,
           outputStatus.red);
  display->drawStr(82, 7, line);

  if (sdStatus.initOk && sdStatus.writeOk && sdStatus.readOk) {
    snprintf(line, sizeof(line), "SD:OK %s %luMB", cardTypeName(sdStatus.cardType),
             (unsigned long)sdStatus.sizeMB);
  } else {
    snprintf(line, sizeof(line), "SD:FAIL %s", sdStatus.error);
  }
  display->drawStr(0, 15, line);

  snprintf(line, sizeof(line), "%s S%d M%d D%d C%d", sdStatus.bus,
           sdStatus.sck, sdStatus.mosi, sdStatus.miso, sdStatus.cs);
  display->drawStr(0, 23, line);

  snprintf(line, sizeof(line), "R %.1f P %.1f", imu.rollDeg, imu.pitchDeg);
  display->drawStr(0, 31, line);

  snprintf(line, sizeof(line), "A %.2f %.2f %.2f g", imu.axG, imu.ayG, imu.azG);
  display->drawStr(0, 39, line);

  snprintf(line, sizeof(line), "MPU:%s %s", mpuPresent ? "OK" : mpuError, addrLine);
  display->drawStr(0, 47, line);

  snprintf(line, sizeof(line), "ENC:%ld P:%s K:%s", encoderCount,
           lastPsh ? "ON" : "off", lastKey ? "ON" : "off");
  display->drawStr(0, 55, line);

  snprintf(line, sizeof(line), "pc%lu kc%lu W%d R%d",
           pshPressCount,
           keyPressCount,
           sdStatus.writeOk,
           sdStatus.readOk);
  display->drawStr(0, 63, line);

  display->sendBuffer();
}

void printStatus() {
  Serial.printf("driver=%s out=%s buzzerMode=%s G=%d Y=%d R=%d B=%d mpu=%s addr=0x%02X who=0x%02X ax=%.3f ay=%.3f az=%.3f gx=%.2f gy=%.2f gz=%.2f roll=%.2f pitch=%.2f enc=%ld psh=%d key=%d ok=%lu fail=%lu scan68=%d scan69=%d sd=%s init=%d write=%d read=%d bus=%s sck=%d mosi=%d miso=%d cs=%d freq=%lu type=%s size=%lu token=%s\n",
                driverLabels[activeDriver],
                outputStatus.label,
                outputStatus.buzzerMode,
                outputStatus.green,
                outputStatus.yellow,
                outputStatus.red,
                outputStatus.buzzer,
                mpuPresent ? "OK" : mpuError,
                activeMpuAddr,
                mpuWhoAmI,
                imu.axG,
                imu.ayG,
                imu.azG,
                imu.gxDps,
                imu.gyDps,
                imu.gzDps,
                imu.rollDeg,
                imu.pitchDeg,
                encoderCount,
                lastPsh,
                lastKey,
                mpuReadOk,
                mpuReadFail,
                addressSeenInScan(MPU_ADDR_PRIMARY),
                addressSeenInScan(MPU_ADDR_ALT),
                sdStatus.error,
                sdStatus.initOk,
                sdStatus.writeOk,
                sdStatus.readOk,
                sdStatus.bus,
                sdStatus.sck,
                sdStatus.mosi,
                sdStatus.miso,
                sdStatus.cs,
                (unsigned long)sdStatus.freqKHz,
                cardTypeName(sdStatus.cardType),
                (unsigned long)sdStatus.sizeMB,
                sdStatus.token);
}

void setup() {
  Serial.begin(115200);
  uint32_t serialStart = millis();
  while (!Serial && millis() - serialStart < 1500) {
    delay(10);
  }

  pinMode(ENC_A, INPUT_PULLUP);
  pinMode(ENC_B, INPUT_PULLUP);
  pinMode(ENC_SW, INPUT_PULLUP);
  pinMode(KEY0, INPUT_PULLUP);
  pinMode(LED_GREEN, OUTPUT);
  pinMode(LED_YELLOW, OUTPUT);
  pinMode(LED_RED, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  setOutputs(false, false, false);
  setBuzzerActiveLow(false);
  runStartupOutputSweep();

  lastA = digitalRead(ENC_A);
  lastPsh = digitalRead(ENC_SW) == LOW;
  lastKey = digitalRead(KEY0) == LOW;

  Wire.begin(I2C_SDA, I2C_SCL);
  Wire.setClock(I2C_CLOCK_HZ);
  Wire.setTimeOut(50);

  Serial.println();
  Serial.println("=== ESP32-S3 MPU-6050 + OLED + encoder/button + SD + LED/buzzer test ===");
  scanI2cBus();
  lastScanMs = millis();
  initMpu6050();
  beginActiveDisplay();
  runSdTest();

  lastDriverSwitchMs = millis();
}

void loop() {
  readEncoder();
  readButtons();

  uint32_t now = millis();
  updateOutputTest(now);

  if (mpuPresent && now - lastImuReadMs >= 50) {
    lastImuReadMs = now;
    if (!readMpu6050(imu)) {
      mpuPresent = false;
      lastMpuRetryMs = now;
    }
  }

  if (!mpuPresent && now - lastMpuRetryMs >= 1000) {
    lastMpuRetryMs = now;
    if (now - lastScanMs >= 3000) {
      lastScanMs = now;
      scanI2cBus();
    }
    initMpu6050();
  }

  if (sdRetestRequested) {
    sdRetestRequested = false;
    runSdTest();
  }

  if (now - lastDrawMs >= 100) {
    lastDrawMs = now;
    drawDisplay();
  }

  if (now - lastSerialMs >= 1000) {
    lastSerialMs = now;
    printStatus();
  }

  (void)lastDriverSwitchMs;
}
