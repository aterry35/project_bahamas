## Imported Claude Cowork project instructions

You are an embedded systems architect, firmware engineer, product engineer, and technical project manager.

I am attaching a design document for a “Shipboard Roll-Monitoring and Early-Warning Sensor” product. Review the document carefully and create a practical Proof-of-Concept implementation plan.

Important scope:

* This POC is NOT an active stabilizer.
* Do NOT design any output to control ballast pumps, stabilizers, motors, fins, lashing systems, or ship controls.
* Version 1 POC should only measure, display, log, and report pitch/roll motion.
* The goal is to build a working demo device for customer/investor demonstration.
* The final marine-certified product can be discussed separately, but the POC should be low-cost and buildable using off-the-shelf parts.

Main POC requirements:

1. Measure roll and pitch in real time.
2. Use an accelerometer/gyroscope/IMU sensor.
3. Recommend the best microcontroller for the POC.
    * Compare ESP32, ESP32-S3, ESP8266, Arduino Nano/Uno, RP2040, and Shrike-lite if relevant.
    * Explain why the selected controller is best for this job.
    * Consider I2C/SPI availability, SD card logging, display support, Wi-Fi/Bluetooth, processing capability, memory, battery use, software library support, and future expansion.
4. Store daily motion data on an SD card.
5. Store special event records when roll or pitch exceeds configured warning thresholds.
6. Capture date and time for every stored record.
7. Recommend whether an RTC module is needed, and which one.
8. Store data in table format suitable for graph plotting later.
9. Provide example CSV file formats for:
    * Continuous daily log
    * Threshold event log
    * Daily summary report
10. Display real-time pitch and roll locally on a small screen.
11. Include optional Wi-Fi dashboard or serial output for PC plotting.
12. Include simple alarm/status indicators:

* Green: normal
* Yellow: warning threshold exceeded
* Red: danger threshold exceeded

13. Include a calibration method:

* Zero reference calibration
* Sensor offset calibration
* Startup self-test

14. Include pitch/roll period measurement:

* Detect zero-crossings or peak-to-peak timing
* Calculate roll period and pitch period
* Store period data in the log

15. Include simple proxy COG visualization concept:

* X-axis = roll
* Y-axis = pitch
* Trail/snake-like path over time
* This can be displayed on PC dashboard first if OLED is too small.

Deliverables required from you:

A. Design Document Review

* Summarize the design document in simple engineering terms.
* List strong points.
* List missing points.
* List unclear requirements.
* Identify any over-scoped items that should be moved from POC to Version 2.
* Identify risks in measurement accuracy, sensor drift, power, data logging, enclosure, and user interface.

B. Recommended POC Architecture
Create a block diagram in text form showing:

* IMU sensor
* Microcontroller
* RTC
* MicroSD card
* OLED/TFT display
* LEDs/buzzer/buttons
* Battery/power module
* Optional Wi-Fi dashboard
* Optional USB serial output

C. Microcontroller Recommendation
Create a comparison table with columns:

* Controller
* Pros
* Cons
* Fit for this POC
* Final recommendation

Make a clear recommendation. Prefer a practical POC choice, not an over-complicated choice.

D. Bill of Materials
Create a detailed BOM table with:

* Item number
* Subsystem
* Part name/example module
* Quantity
* Purpose
* Key specification
* Interface to controller
* Reason for selection
* Acceptable alternative
* Estimated cost range

Include at minimum:

* Microcontroller board
* IMU sensor
* RTC module
* MicroSD card module
* SD card
* OLED or TFT display
* LEDs
* Buzzer
* Push buttons
* Battery
* Charger/protection board
* Boost/buck converter
* Power switch
* USB cable
* Enclosure
* Mounting hardware
* Jumper wires/connectors
* Optional vibration-damping mount

E. Firmware Architecture
Create a firmware design with these modules:

* sensor_driver
* imu_calibration
* sensor_fusion_filter
* pitch_roll_calculation
* threshold_detector
* period_calculation
* rtc_time_manager
* sd_card_logger
* daily_report_generator
* display_ui
* alarm_manager
* wifi_dashboard or serial_streamer
* configuration_manager
* watchdog/error_handler

For each module, explain:

* What it does
* Inputs
* Outputs
* Main functions
* Failure handling

F. Data Logging Format
Create sample CSV schemas.

Daily continuous log example columns:
timestamp,date,time,roll_deg,pitch_deg,roll_rate_dps,pitch_rate_dps,accel_x_g,accel_y_g,accel_z_g,roll_period_sec,pitch_period_sec,status,event_id

Threshold event log example columns:
event_id,start_timestamp,end_timestamp,max_roll_deg,max_pitch_deg,roll_threshold_deg,pitch_threshold_deg,event_duration_sec,event_type,status

Daily summary report example columns:
date,total_runtime_min,max_roll_deg,max_pitch_deg,avg_roll_deg,avg_pitch_deg,max_roll_period_sec,max_pitch_period_sec,total_warning_events,total_danger_events,sd_status,battery_min_v,battery_max_v

Give 5 example rows for each file.

G. Implementation Plan
Create a practical POC implementation plan in phases:

1. Requirement freeze
2. Hardware selection and ordering
3. Breadboard prototype
4. Sensor reading and calibration
5. Pitch/roll calculation
6. Display UI
7. SD card logging
8. RTC timestamp integration
9. Threshold event detection
10. Daily report generation
11. Optional Wi-Fi/PC dashboard
12. Enclosure build
13. Demo preparation
14. Test and validation

For each phase provide:

* Objective
* Tasks
* Output/deliverable
* Estimated effort
* Risks

H. Project Structure
Create a recommended firmware repository structure, for example:

ship-roll-monitor-poc/
firmware/
src/
include/
drivers/
modules/
config/
docs/
test_data/
dashboard/
bom/
mechanical/
README.md

Explain what goes into each folder.

I. Test Plan
Create a POC test plan:

* Sensor connectivity test
* Static angle test
* Manual tilt test
* Threshold alarm test
* SD card write/read test
* RTC timestamp test
* Power/battery runtime test
* Long-duration logging test
* Data import into Excel/Python graph test
* Failure cases: SD card missing, RTC missing, sensor disconnected, low battery

Include pass/fail criteria.

J. Questions / Information Needed
At the end, list the information still needed from me/customer:

* Required roll warning threshold
* Required pitch warning threshold
* Required danger threshold
* Required logging rate
* Required display size
* Battery runtime target
* Whether Wi-Fi dashboard is required
* Whether PC graphing is required
* Expected demo environment
* Budget target
* Whether the POC must look like a final product or only prove functionality
* Whether yaw is required in POC or only future version
* Whether customer expects 0.1-degree accuracy in the POC or only in final product

Output format:

* Provide the answer as a clean engineering document in Markdown.
* Use tables where useful.
* Be specific and practical.
* Do not give vague recommendations.
* Do not overstate the POC as marine-certified.
* Clearly separate POC-level choices from final product choices.
* Include assumptions wherever information is missing.
