# Wi-Fi Dashboard Setup

## Purpose

The Wi-Fi dashboard gives the POC a PC/phone browser view for live roll, pitch,
periods, alarm status, SD status, threshold settings, and a roll-vs-pitch trail.
It is a monitoring and configuration interface only. It does not provide any
ship-control output.

## Startup Behavior

On boot the firmware checks saved Wi-Fi settings in ESP32 NVS.

- If saved Wi-Fi exists, the device connects as a station.
- If no saved Wi-Fi exists, the device starts a setup access point.
- The setup AP SSID is `ROLL_MONITOR_<last4>`, based on the ESP32 chip ID.
- After station Wi-Fi connects, the OLED header shows the assigned IP address.

Open the displayed IP in a browser.

## Pages

| Path | Purpose |
|---|---|
| `/` | Live dashboard home page |
| `/config` | Wi-Fi, MQTT, threshold, OLED, buzzer, logging, and filter settings |
| `/scan` | Nearby Wi-Fi scan JSON |
| `/api/live` | Live telemetry JSON |
| `/api/config` | Current configuration JSON |

## Dashboard Home

The home page shows:

- Heel / roll angle in degrees
- Trim / pitch angle in degrees
- Roll and pitch periods
- Roll-vs-pitch trail as a proxy COG/tilt-vector plot
- Roll and pitch trend plot
- Alarm state
- Active threshold event ID
- SD logger status
- Wi-Fi and MQTT status
- Daily max roll/pitch and event counts
- Current thresholds and MQTT topic

The COG trail is a proxy visualization using roll on the X-axis and pitch on the
Y-axis. It is not a true vessel center-of-gravity measurement.

## Configuration Page

The configuration page supports:

- Wi-Fi SSID/password
- MQTT broker, port, username, and password
- Roll warning/danger thresholds
- Pitch warning/danger thresholds
- OLED contrast
- Buzzer enable/disable
- SD logging enable/disable
- Log rate
- Complementary filter alpha
- Network reset

Settings are stored in NVS and survive reboot.

## MQTT

If MQTT is configured and reachable, telemetry is published once per second:

```text
rollmon/<chip-id>/telemetry
```

The retained status topic is:

```text
rollmon/<chip-id>/status
```

If the broker is unreachable, MQTT retries are backed off so the web dashboard
keeps running. The dashboard will show `connecting (-2)` until the broker and
port are corrected or the MQTT broker field is cleared.

## Verification Commands

Compile:

```bash
arduino-cli compile --fqbn esp32:esp32:esp32s3 firmware/roll_monitor
```

Upload:

```bash
arduino-cli upload -p /dev/cu.usbmodem5C4D0364681 --fqbn esp32:esp32:esp32s3 firmware/roll_monitor
```

Monitor:

```bash
arduino-cli monitor -p /dev/cu.usbmodem5C4D0364681 -c baudrate=115200
```

Probe the dashboard API from the same network:

```bash
curl http://<device-ip>/api/live
```

Expected response includes fields such as `roll_deg`, `pitch_deg`, `status`,
`sd_ok`, `wifi`, `mqtt`, and `mqtt_topic`.

## Known Current Status

The dashboard has been verified at `http://192.168.1.192/` on the current test
network. The latest flashed test returned live JSON from `/api/live` and stayed
stable through repeated failed MQTT retries.

The saved MQTT broker at the time of verification was `192.168.1.247:1884`,
which was not reachable from the device. That affects MQTT only; it should not
stop the dashboard.
