#!/usr/bin/env bash
set -euo pipefail

# Build script for SmallTV Ultra Desk Pet firmware (ESP8266 / PlatformIO)
# Usage:
#   ./build.sh                  # Build firmware.bin only
#   ./build.sh --flash <ip>     # Build and OTA-upload to http://<ip>/update

PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PIO="${PIO:-$HOME/.platformio/penv/bin/pio}"
BIN="$PROJECT_DIR/.pio/build/smalltv_ultra/firmware.bin"

if [[ ! -x "$PIO" ]]; then
  if command -v pio >/dev/null 2>&1; then
    PIO="$(command -v pio)"
  else
    echo "Error: PlatformIO ('pio') not found. Install it from https://platformio.org/install/cli" >&2
    exit 1
  fi
fi

echo "==> Building firmware..."
"$PIO" run -d "$PROJECT_DIR"
echo "==> Built: $BIN"

if [[ "${1:-}" == "--flash" ]]; then
  TARGET="${2:-192.168.0.126}"
  echo "==> Uploading OTA to http://${TARGET}/update ..."
  curl -fsS --max-time 60 -F "firmware=@${BIN}" "http://${TARGET}/update"
  echo ""
  echo "==> Done! Device is rebooting."
fi
