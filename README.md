# Shipboard Roll/Pitch Monitor POC

Proof-of-concept firmware and documentation for a passive shipboard roll and
pitch monitor. The POC measures, displays, logs, and reports vessel motion. It
does not control ballast, stabilizers, motors, fins, lashing systems, or ship
controls.

## Current Hardware

- ESP32-S3 DevKitC-1
- MPU-6050 IMU on I2C
- SSD1306 128x64 OLED on I2C
- microSD card logging over SPI
- Green/yellow/red status LEDs
- Buzzer and local buttons/encoder
- Wi-Fi dashboard with optional MQTT telemetry

The current V1 wiring and verified pin map are documented in
`CLAUDE.md` and `Docs/Wiring_Connection_Guide.md`.

## Firmware

Main firmware lives in:

```text
firmware/roll_monitor/
```

Build with Arduino CLI:

```bash
arduino-cli compile --fqbn esp32:esp32:esp32s3 firmware/roll_monitor
```

Upload example:

```bash
arduino-cli upload -p /dev/cu.usbmodem5C4D0364681 --fqbn esp32:esp32:esp32s3 firmware/roll_monitor
```

External Arduino libraries currently used:

- U8g2
- PubSubClient

## Wi-Fi Dashboard

After Wi-Fi is configured, the OLED header shows the station IP address. Open
that IP in a browser to view the live roll/pitch dashboard.

Key endpoints:

- `/` - live dashboard
- `/config` - Wi-Fi, MQTT, threshold, OLED, buzzer, and logging settings
- `/api/live` - live JSON telemetry
- `/api/config` - current configuration JSON

See `Docs/WiFi_Dashboard_Setup.md` for setup and troubleshooting.

## Documentation

Important docs:

- `Docs/POC_Implementation_Plan_Roll_Monitor.md`
- `Docs/Software_Design_Document.md`
- `Docs/Wiring_Connection_Guide.md`
- `Docs/OLED_UI_Design_and_Controls.md`
- `Docs/WiFi_Dashboard_Setup.md`

## Scope Guard

This repository is for a low-cost proof-of-concept demonstration only. It is
not marine-certified and is not an active stabilization or vessel-control
system.
