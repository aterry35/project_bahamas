# Kickoff prompt for the new Claude Code session

Open a terminal in this project folder and run `claude` (Claude Code). It will auto-read `CLAUDE.md`. Then paste the prompt below to start.

---

You are continuing an embedded firmware project (ESP32-S3 "Shipboard Roll/Pitch Monitor" POC). The planning and design phase is done in a separate tool; you're taking over the build.

Before doing anything, read these files in the repo:
1. `CLAUDE.md` — current hardware-as-built, the live pin map, what's verified, and the next steps. THIS is the current truth.
2. `Software_Design_Document.md` — the formal SDD (architecture, the 14 modules + interfaces, data types, timing model, algorithms). Build to this.
3. `UI_Design_OLED_v1.md` — the V1 on-device UI for the 128×64 OLED (current display).
4. `AGENTS.md` — the original customer brief / requirements (background).

Hard scope guard: this device only measures/displays/logs/reports roll & pitch. It must NOT generate any control output (no stabilizers/ballast/fins/motors). Not marine-certified.

Current state: ESP32-S3 with I²C OLED (SSD1306 0x3C) + MPU-6050 (0x68) on GPIO11/12, encoder on 4/5/6, KEY0 on 7, microSD on its own SPI (SCK13/MOSI14/MISO15/CS10), status LEDs on 38/39/40 (330Ω), buzzer on 41. **ALL of this hardware is verified working** by `mpu6050_oled_encoder_test/mpu6050_oled_encoder_test.ino` — treat that sketch as the golden reference and lift its proven init/read code (OLED via U8g2 HW I²C, MPU via raw Wire registers, SD write/read, LED/buzzer). The 2.0″ TFT was abandoned (faulty).

Arduino IDE + arduino-cli are installed on this machine, so you can compile and upload directly (FQBN `esp32:esp32:esp32s3`, board on the UART/CP2102 USB-C port). Use a tight build → flash → fix loop and ask me what shows on the OLED / serial after each flash.

Hardware testing is done, so skip bench tests. Start by proposing a short plan to stand up the firmware repo skeleton per SDD §14.2 with the V1 pin map in `pins_config.h` (copy the `#define`s from the golden test sketch), confirm it compiles, then build the core loop (sensor_driver → calibration → fusion → pitch/roll → Simple Home on the OLED). Wait for my go-ahead before writing the full module set.
