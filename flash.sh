#!/bin/bash
# Compile and upload the alarm.
# Usage: ./flash.sh <esp32|s2|m4> [mode]   (esp32 = HUZZAH32, s2 = ESP32-S2 Feather)
#   (no mode)  the alarm with real sleep times (30 min wet / 10 min dry)
#   test       short sleeps (30 s wet / 20 s dry); on the M4 the sleep is faked so USB stays up
#   calibrate  print the raw sensor reading once a second
#   volume     volume sweep: N beeps, then the first line at volume N/10, for N = 1..10
#   diag       audio diagnostic: 5 beeps at 22050, 44100, 48000 Hz, with underrun counts (ESP32)
#   build      compile the alarm only, no upload
# Override the port with PORT=/dev/cu.xxx.
set -euo pipefail
cd "$(dirname "$0")"

usage() { sed -n '2,10p' "$0" | sed 's/^# \{0,1\}//'; exit 1; }
BOARD="${1:-}"; MODE="${2:-}"
case "$BOARD" in
  esp32) FQBN="esp32:esp32:featheresp32"; VID="0x10c4" ;;          # HUZZAH32: CP2104 USB-serial
  s2) FQBN="esp32:esp32:adafruit_feather_esp32s2"; VID="0x239a 0x303a" ;;  # native USB: app / ROM bootloader
  m4) FQBN="adafruit:samd:adafruit_feather_m4"; VID="0x239a" ;;    # Feather M4: native USB (Adafruit)
  *) usage ;;
esac
DEFINE=""
case "$MODE" in
  "" | build) ;;
  test) DEFINE="-DTEST_MODE" ;;
  calibrate) DEFINE="-DCALIBRATE" ;;
  volume) DEFINE="-DVOLUME_SWEEP" ;;
  diag) DEFINE="-DAUDIO_DIAG" ;;
  *) usage ;;
esac
BUILD="build/$BOARD${DEFINE:+-$MODE}"

arduino-cli compile -b "$FQBN" --output-dir "$BUILD" \
  --build-property "compiler.cpp.extra_flags=$DEFINE" thirsty
[ "$MODE" = build ] && exit 0

find_port() {
  arduino-cli board list --format json | VID="$VID" python3 -c '
import json, os, sys
for p in json.load(sys.stdin).get("detected_ports", []):
    if p["port"].get("properties", {}).get("vid", "").lower() in os.environ["VID"].split():
        print(p["port"]["address"]); break'
}
PORT="${PORT:-$(find_port)}"
if [ -z "$PORT" ]; then
  if [ "$BOARD" = s2 ]; then
    echo ">>> No ESP32-S2 Feather on USB. It's off USB while asleep: hold BOOT, tap RESET, release"
    echo ">>> BOOT (ROM bootloader), then press RESET after the upload. Waiting 60 s..."
  elif [ "$BOARD" = m4 ]; then
    echo ">>> No Feather M4 on USB. It's off USB while asleep: double-tap RESET (LED pulses) to"
    echo ">>> enter the bootloader. Waiting 60 s..."
  else
    echo ">>> No HUZZAH32 found. Plug it in over USB. Waiting 60 s..."
  fi
  for ((i = 0; i < 60; i++)); do PORT="$(find_port)"; [ -n "$PORT" ] && break; sleep 1; done
  [ -n "$PORT" ] || { echo "No board appeared." >&2; exit 1; }
fi

echo "Uploading to $PORT..."
arduino-cli upload -b "$FQBN" -p "$PORT" --input-dir "$BUILD" thirsty
