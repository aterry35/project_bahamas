/*
 * Input-only bring-up test for the EC11 display board.
 *
 * This intentionally does not initialise the display. It verifies the wiring
 * for the rotary encoder, encoder push switch, KEY0 button, and backlight pin.
 */

#include <Arduino.h>

#define TFT_BLK   21
#define ENC_A      4  // TRA / CLK
#define ENC_B      5  // TRB / DT
#define ENC_SW     6  // PSH / encoder press
#define KEY0       7  // KO / KEY0

long encCount = 0;
int lastA = HIGH;
bool lastPsh = false;
bool lastKey = false;
long lastPrintedCount = -999999;
uint32_t lastHeartbeatMs = 0;

void printState(const char *reason) {
  bool psh = digitalRead(ENC_SW) == LOW;
  bool key = digitalRead(KEY0) == LOW;

  Serial.printf("%s knob=%ld A=%d B=%d PSH=%s KEY0=%s\n",
                reason,
                encCount,
                digitalRead(ENC_A),
                digitalRead(ENC_B),
                psh ? "PRESSED" : "released",
                key ? "PRESSED" : "released");

  lastPsh = psh;
  lastKey = key;
  lastPrintedCount = encCount;
}

void setup() {
  pinMode(TFT_BLK, OUTPUT);
  digitalWrite(TFT_BLK, HIGH);

  pinMode(ENC_A, INPUT_PULLUP);
  pinMode(ENC_B, INPUT_PULLUP);
  pinMode(ENC_SW, INPUT_PULLUP);
  pinMode(KEY0, INPUT_PULLUP);
  lastA = digitalRead(ENC_A);

  Serial.begin(115200);
  uint32_t serialStart = millis();
  while (!Serial && millis() - serialStart < 2000) {
    delay(10);
  }

  Serial.println();
  Serial.println("=== INPUT ONLY TEST ===");
  Serial.println("Pins: TRA/A=GPIO4 TRB/B=GPIO5 PSH=GPIO6 KEY0=GPIO7 BLK=GPIO21");
  Serial.println("Turn knob, press knob, press KEY0.");
  printState("BOOT");
}

void loop() {
  digitalWrite(TFT_BLK, HIGH);

  int a = digitalRead(ENC_A);
  if (a != lastA) {
    if (digitalRead(ENC_B) != a) encCount++;
    else encCount--;
    lastA = a;
  }

  bool psh = digitalRead(ENC_SW) == LOW;
  bool key = digitalRead(KEY0) == LOW;

  if (encCount != lastPrintedCount) {
    printState("ENC");
  }
  if (psh != lastPsh) {
    printState("PSH");
  }
  if (key != lastKey) {
    printState("KEY0");
  }

  if (millis() - lastHeartbeatMs >= 2000) {
    lastHeartbeatMs = millis();
    printState("HEARTBEAT");
  }

  delay(2);
}
