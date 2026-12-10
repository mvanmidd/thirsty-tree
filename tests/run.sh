#!/bin/bash
# Host unit tests for the shared core, then a compile of every board/mode combination.
# Usage: tests/run.sh          (all)   tests/run.sh unit   (host tests only)
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build

echo "== host unit tests =="
c++ -std=c++17 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -Ithirsty/src \
  tests/test_core.cpp thirsty/src/core/*.cpp -o build/test_core
build/test_core
echo "(wrote build/song.wav and build/alarm.wav = song + battery beeps at 50%: 'afplay build/alarm.wav')"
[ "${1:-}" = unit ] && exit 0

echo "== firmware builds =="
for target in esp32:esp32:featheresp32 esp32:esp32:adafruit_feather_esp32s2 adafruit:samd:adafruit_feather_m4; do
  for define in "" -DTEST_MODE -DCALIBRATE -DVOLUME_SWEEP -DAUDIO_DIAG; do
    printf '%-36s %-12s ' "$target" "${define:-(release)}"
    out=$(arduino-cli compile -b "$target" --build-path "build/ci-${target//:/_}${define}" \
      --build-property "compiler.cpp.extra_flags=$define -Wall" --warnings all thirsty 2>&1) \
      || { echo FAIL; echo "$out"; exit 1; }
    warn=$(echo "$out" | grep -E "thirsty/.*warning" || true)
    [ -n "$warn" ] && { echo "WARNINGS"; echo "$warn"; exit 1; }
    echo "$out" | grep -o "Sketch uses [0-9]* bytes"
  done
done
echo "all passed"
