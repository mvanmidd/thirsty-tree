# Thirsty Tree on the Adafruit ESP32-S2 Feather

The ESP32-S2 Feather (Adafruit product 5000) is the low-power board for this project. Adafruit quotes
80–100 µA in deep sleep from the battery. The HUZZAH32 measured about 6 mA, which emptied a 350 mAh cell
in about 2½ days (see [README-ESP32.md](README-ESP32.md#caveats)). The S2 has native USB, so it has no
USB-serial chip drawing current while it sleeps.

**Status: working, tested 2026-12-09** (the board with the LC709203F fuel gauge). Sleep current read 0 mV on a
1 Ω shunt (under about 0.1 mA, the meter's limit), against 6 mV for the HUZZAH32. Song, Sheet logging, timer
wake and the battery reading all work. Still to do: calibrate the sensor in the tree-stand water.

## Parts and wiring

The parts and the FeatherWing are the same as on the HUZZAH32. Every signal sits in the same header position,
so **the existing wing fits without rewiring**. Only the GPIO numbers behind the labels change:

| Signal | Header position | S2 label | GPIO | Notes |
|---|---|---|---|---|
| Amp Vin | BAT | BAT | – | Keep the battery plugged in, as on the HUZZAH32. |
| Amp BCLK | long header, TX | TX | 39 | |
| Amp LRC | short header, 7th from BAT | 10 | 10 | |
| Amp DIN | short header, 6th from BAT | 11 | 11 | |
| Amp SD | short header, 9th from BAT | 6 | 6 | Held low through deep sleep. 10 kΩ to GND on the wing. |
| Lower float | long header, A1 | A1 | 17 | Switch to GND. Internal pull-up only while reading. Never driven. |
| Upper float | long header, A2 | A2 | 16 | Switch to GND. **Remove the wing's old 100 kΩ pull-down** (see below). |
| Floats' common | GND | GND | – | The third pin of the old sensor connector. |
| Power switch | EN to GND | EN | – | Same as before: closed = off. |
| Reset button (optional) | RST to GND | RST | – | Momentary pushbutton, for flashing with the case closed (see below). |

**Water sensor: two float switches** (since 2026-12-20), about ½" apart, replacing the resistive probe
on its 3-pin connector. Mount each float so its contact **closes when the float rises**. Then a broken
wire or a dirty contact reads as open, which means dry, so the alarm sounds. The firmware reports a
level code: 0 = both down (dry, alarm), 1 = lower up only (wet), 2 = both up (wet), 3 = upper up only.
Level 3 can't happen with healthy switches, so it's a sensor fault and also sounds the alarm. In the
Sheet, `waterSensor` is the upper float and `waterSensor2` the lower: 1 = float up (water), 0 = down. The pins sit on internal pull-downs between readings and
in deep sleep, so a closed float draws no current. To go back to the resistive sensor, comment out
`SENSOR_FLOATS` in `config.h`.

- **Flash the float firmware before connecting the floats.** The resistive firmware drives A1 high to
  power the probe, and that would short through a closed lower float.
- **Remove the 100 kΩ pull-down from A2 on the wing.** Against the S2's roughly 45 kΩ internal pull-up,
  an open upper float would sit at about 2.3 V. That's below the S2's guaranteed logic-high level
  (0.75 × 3.3 V ≈ 2.5 V), so the reading would be unreliable. If you'd rather keep the resistor, add
  10 kΩ from A2 to 3V instead.

Why these pins work on the S2:
- **Sleep holds:** sensor power (17) and SD (6) are both RTC pins (0–21 on the S2), so they're held low
  through deep sleep.
- **A2 (GPIO16) is on ADC2,** which can't read while Wi-Fi is on. The firmware reads the sensor (including the
  2-second recheck) before Wi-Fi starts, so this doesn't matter.
- **I2S:** the S2 routes I2S to any pin, so TX/10/11 are fine.

**Battery:** the S2 has no battery-divider pin. It reads the battery from its I2C fuel gauge: an LC709203F on
older boards, a MAX17048 on boards made since mid-2023. The firmware tries both and prints
`fuel gauge: MAX17048` (or `LC709203F`, or `none found` plus an I2C scan) at each boot.
Adafruit's LC709203F library fails its setup on this board, so the firmware talks to that chip directly: it
sets it to operational mode and reads its voltage register. The MAX17048 path uses Adafruit's library and
hasn't been tried on a board yet.

**Sleep power:** before sleeping, the firmware turns off the board's switched power for the NeoPixel and the
STEMMA QT/I2C connector (GPIO 7, plus GPIO 21 on early revisions), as Adafruit recommends for the lowest current.

## Toolchain

Same as the HUZZAH32: the `esp32:esp32` core (tested with 3.3.12). It also needs one library, for the newer boards'
fuel gauge (already installed on this Mac):

```sh
arduino-cli lib install "Adafruit MAX1704X"
```

## Build and flash

```sh
./flash.sh s2 calibrate   # print raw sensor readings once a second
./flash.sh s2 volume      # volume sweep
./flash.sh s2 test        # alarm with short sleeps: 30 s wet / 20 s dry
./flash.sh s2             # alarm with real sleep times: 30 min / 10 min
./monitor.sh 120          # print serial output
```

**USB goes away while the S2 sleeps**, as on the M4. To flash:
1. Run `./flash.sh s2 [mode]`. It waits up to 60 s for the board to appear.
2. Press **RESET** (on the board, or a button from **RST** to **GND** on the wing).

After a manual reset or power-on, the firmware runs one normal wake (sensor, song if dry, logging), then stays
awake until 60 s after boot (`FLASH_WINDOW_MS` in `config.h`) instead of sleeping, so `flash.sh` can find it.
Timer wakes don't wait, so this costs battery only when you press RESET.

**If that fails** (for example, firmware that crashes before USB starts): hold **BOOT**, tap **RESET**, release
**BOOT** to start the chip's ROM bootloader, and run `flash.sh` again; it also looks for the bootloader's USB ID.
Press **RESET** after the upload, since the ROM bootloader may not start the new program by itself.

In the `test`, `calibrate`, `volume` and `diag` builds, the board waits up to 3 s at boot for the serial monitor
to reconnect, so `./monitor.sh` catches each wake's output. The real alarm build doesn't wait. Its output
after a sleep is mostly lost, because the USB port reappears too late. Use the Google Sheet to see what it's doing.

## Bring-up checklist

1. **Floats:** run `./flash.sh s2 calibrate`, then `./monitor.sh`. Lift each float by hand. The log
   should step through `both floats down -> dry`, `lower float up -> wet`, `both floats up -> wet`, and
   lifting only the upper one should show `SENSOR FAULT`. No calibration is needed. *(Resistive sensor,
   for reference:)* put the sensor in the real tree-stand water. With no sensor connected it reads about 1 (ADC offset near 0 V; the HUZZAH32's ADC clips that to 0). The S2's ADC reads differently from the HUZZAH32's, so its numbers won't match. `DRY_THRESHOLD` in the
   S2 section of `thirsty/config.h` is **150**. Calibrated 2026-12-09 in tap water: dry 0, submerged about
   630–990, just pulled out 400 dropping to 160 within about 15 s, and a line of water clinging across the bottom
   of the traces about 120–165. So a clinging film can briefly hold off the alarm until it dries a little. The S2
   reads about 1.3–1.5× higher than the HUZZAH32 for the same voltage, but 150 was kept because higher thresholds
   gave false alarms in the tree water. The fault limits (2500
   powered, 200 unpowered) apply too: a healthy sensor must stay well below 2500 when submerged.
2. **Battery:** check that the log shows a fuel gauge, and that `battery=...mV` matches a meter across the battery
   to within about 0.1 V.
3. **Volume:** run `./flash.sh s2 volume`. The amp and speaker are the same, so the HUZZAH32's setting should
   still be right.
4. **Logic:** run `./flash.sh s2 test` and confirm dry plays and wet stays quiet, as in
   [README-ESP32.md](README-ESP32.md#bring-up-checklist).
5. **Sleep current:** use the 1 Ω shunt in series with the battery, USB unplugged, while the board sleeps.
   Expect about 0.1 mV (0.1 mA), at the limit of the Fluke's resolution. If it reads several mV, something is
   still powered.
6. Flash the real alarm with `./flash.sh s2`, then do the fail-safe checks from the ESP32 checklist.

## Google Sheet logging

Same as the HUZZAH32: see [README-ESP32.md](README-ESP32.md#google-sheet-logging). It uses the same
`thirsty/secrets.h`.

With the S2's low sleep current, Wi-Fi becomes the main battery cost: about 0.15 mAh per logged wake, versus
about 2.4 mAh/day for sleeping. `LOG_EVERY_N_WAKES` in `config.h` logs only every Nth wake. Alarm wakes, and the
first quiet wake after an alarm, are always logged.

| `LOG_EVERY_N_WAKES` | Rows while wet | Total per day (no alarms) | 350 mAh lasts |
|---|---|---|---|
| 1 (default) | every 30 min | ~10 mAh | ~5 weeks |
| 4 | every 2 h | ~5 mAh | ~10 weeks |

These are estimates from Adafruit's sleep figure. Measure the real sleep current to check them.
