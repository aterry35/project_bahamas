/*
 * No-serial input test using the display backlight as feedback.
 *
 * Idle: one very short heartbeat blink every 2 seconds.
 * Encoder rotation: one bright blink.
 * Encoder press (PSH): two bright blinks.
 * KEY0 press: three bright blinks.
 */

#include <Arduino.h>

#define TFT_BLK   21
#define ENC_A      4
#define ENC_B      5
#define ENC_SW     6
#define KEY0       7

int lastA = HIGH;
bool lastPsh = false;
bool lastKey = false;
uint32_t lastHeartbeatMs = 0;

void blinkBacklight(int count, int onMs = 120, int offMs = 120) {
  for (int i = 0; i < count; i++) {
    digitalWrite(TFT_BLK, HIGH);
    delay(onMs);
    digitalWrite(TFT_BLK, LOW);
    delay(offMs);
  }
}

void setup() {
  pinMode(TFT_BLK, OUTPUT);
  digitalWrite(TFT_BLK, LOW);

  pinMode(ENC_A, INPUT_PULLUP);
  pinMode(ENC_B, INPUT_PULLUP);
  pinMode(ENC_SW, INPUT_PULLUP);
  pinMode(KEY0, INPUT_PULLUP);
  lastA = digitalRead(ENC_A);
  lastPsh = digitalRead(ENC_SW) == LOW;
  lastKey = digitalRead(KEY0) == LOW;

  // Startup marker: five quick blinks means firmware is running.
  blinkBacklight(5, 80, 80);
}

void loop() {
  int a = digitalRead(ENC_A);
  if (a != lastA) {
    lastA = a;
    blinkBacklight(1);
  }

  bool psh = digitalRead(ENC_SW) == LOW;
  if (psh && !lastPsh) {
    blinkBacklight(2);
  }
  lastPsh = psh;

  bool key = digitalRead(KEY0) == LOW;
  if (key && !lastKey) {
    blinkBacklight(3);
  }
  lastKey = key;

  if (millis() - lastHeartbeatMs >= 2000) {
    lastHeartbeatMs = millis();
    blinkBacklight(1, 20, 20);
  }

  delay(2);
}
