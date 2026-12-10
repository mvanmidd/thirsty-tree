#!/bin/bash
# Print serial output from the board for N seconds (default 60). Ctrl-C to stop early.
# Finds the HUZZAH32 (/dev/cu.usbserial-*) or a native-USB board (M4, ESP32-S2: /dev/cu.usbmodem*).
# Usage: ./monitor.sh [seconds] [baud]   (override port with PORT=/dev/cu.xxx)
SECS="${1:-60}"; BAUD="${2:-115200}"
end=$(( $(date +%s) + SECS ))
find_port() { ls /dev/cu.usbserial-* /dev/cu.SLAB_USBtoUART* /dev/cu.usbmodem* 2>/dev/null | head -1; }
while [ "$(date +%s)" -lt "$end" ]; do
  P="${PORT:-$(find_port)}"
  if [ -z "$P" ] || [ ! -e "$P" ]; then sleep 1; continue; fi   # M4 comes and goes with sleep/reset
  echo "(reading $P)"
  exec 3<>"$P"; stty -f "$P" "$BAUD" raw -echo
  while [ "$(date +%s)" -lt "$end" ] && [ -e "$P" ]; do
    IFS= read -r -t 1 line <&3 2>/dev/null && echo "${line%$'\r'}"
  done
  exec 3<&-
done
