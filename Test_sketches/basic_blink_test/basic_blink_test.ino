/*
 * Basic ESP32-S3 alive test.
 *
 * No display driver and no input code. This only toggles GPIO21, which is the
 * display-board BLK/backlight wire in the project pin sheet. If the backlight
 * blinks once per second, the ESP32-S3 is booting and running this sketch.
 */

#include <Arduino.h>

#define TEST_BLK_PIN 21

bool on = false;

void setup() {
  pinMode(TEST_BLK_PIN, OUTPUT);
  digitalWrite(TEST_BLK_PIN, LOW);

  Serial.begin(115200);
  delay(500);
  Serial.println();
  Serial.println("=== BASIC BLINK TEST ===");
  Serial.println("GPIO21 / display BLK toggles once per second.");
}

void loop() {
  on = !on;
  digitalWrite(TEST_BLK_PIN, on ? HIGH : LOW);

#if defined(RGB_BUILTIN)
  // Some ESP32-S3 DevKit boards expose an addressable RGB LED through this API.
  neopixelWrite(RGB_BUILTIN, on ? 0 : 16, on ? 16 : 0, 0);
#endif

  Serial.printf("blink GPIO21=%s\n", on ? "HIGH" : "LOW");
  delay(1000);
}
