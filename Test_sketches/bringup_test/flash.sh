#!/usr/bin/env bash
# One-shot flash + monitor for the ESP32-S3 bring-up test.
# Prereq (once):  brew install arduino-cli       (macOS)
# Run:            bash flash.sh
# Plug the board into the UART (CP2102) USB-C port first.

set -e
SKETCH_DIR="$(cd "$(dirname "$0")" && pwd)"
FQBN="esp32:esp32:esp32s3"

echo ">> Setting up toolchain (safe to re-run)..."
arduino-cli config init --overwrite >/dev/null 2>&1 || true
arduino-cli config add board_manager.additional_urls \
  https://espressif.github.io/arduino-esp32/package_esp32_index.json >/dev/null 2>&1 || true
arduino-cli core update-index
arduino-cli core install esp32:esp32
arduino-cli lib install "GFX Library for Arduino"

echo ">> Detecting serial port..."
PORT=$(arduino-cli board list | grep -iE "usbserial|SLAB|CP210|wchusb|cu\.usb" | awk '{print $1}' | head -n1)
if [ -z "$PORT" ]; then
  echo "!! No serial port found. Plug into the UART port, or run 'arduino-cli board list' and pass the port manually."
  exit 1
fi
echo "   Using port: $PORT"

echo ">> Compiling..."
arduino-cli compile --fqbn "$FQBN" "$SKETCH_DIR"

echo ">> Uploading..."
arduino-cli upload -p "$PORT" --fqbn "$FQBN" "$SKETCH_DIR"

echo ">> Opening serial monitor @115200 (Ctrl-C to exit)..."
arduino-cli monitor -p "$PORT" -c baudrate=115200
