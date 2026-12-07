# Thirsty Tree on the Adafruit Feather M4 Express (SAMD51)

## Parts

- Adafruit Feather M4 Express
- MAX98357A I2S amp breakout and a 4–8 Ω speaker
- Resistive water sensor (SL067-style, pins S / + / −)
- LiPo battery in the JST jack

## Wiring

| From | Feather M4 pin (silkscreen) | Notes |
|---|---|---|
| Amp **Vin** | **BAT** (needs the battery plugged in, even on USB; see below) | Battery voltage is fine for the amp. |
| Amp **GND** | **GND** | |
| Amp **BCLK** | **TX** (D1) | Set by the SAMD51's I2S hardware, so it can't move. |
| Amp **LRC** | **10** | Set by the SAMD51's I2S hardware, so it can't move. |
| Amp **DIN** | **11** | Set by the SAMD51's I2S hardware, so it can't move. |
| Amp **SD** | **6** | High = amp on. Stays driven low while asleep. |
| Amp **GAIN** | not connected | 9 dB. Tie to GND for 12 dB if it's too quiet. |
| Speaker | amp **+ / −** (screw terminal; see below for a speaker with a plug) | |
| Sensor **+** | **A1** | Powered only while reading. Stays low while asleep. |
| Sensor **S** | **A2** | Analog input. |
| 100 kΩ resistor | **A2** to **GND** | Required: makes an unplugged sensor read dry, so it sets off the alarm. |
| 10 kΩ resistor | amp **SD** to **GND** | Keeps the amp off while the board is off (power switch). |
| Power switch | **EN** to **GND** | Slide switch, closed = off. See "Power switch" in [README.md](README.md#power-switch). |
| Sensor **−** | **GND** | |

The three I2S pins are fixed. SD (6) and sensor + (A1) were chosen so the HUZZAH32 can use the same
physical positions, so one wing or harness fits both boards (see "One FeatherWing for both boards" in
[README.md](README.md)). Pin 13 (the red LED) and the SPI/I2C pins are left alone.
The battery voltage is read on the board's internal divider (A6) and printed on each wake.

**Keep the battery plugged in, even on the bench.** With USB but no battery, BAT carries the charger chip's
output, which can't supply the amp's current bursts. The amp clicks and buzzes at random note starts,
which sounds like a digital glitch or a bad speaker but is neither.

**A speaker with a tiny plug:** micro speakers often come with a 1.25 mm-pitch plug (Molex PicoBlade, "JST 1.25").
The amp has a screw terminal instead. Either cut the plug off, leaving as much wire as you can, strip ~5 mm and screw
the wires in, or buy a matching pigtail so the speaker stays swappable. Polarity doesn't matter for a single speaker.

## Toolchain (one time; already set up on this Mac)

```sh
arduino-cli config add board_manager.additional_urls \
  https://adafruit.github.io/arduino-board-index/package_adafruit_index.json
arduino-cli core update-index
arduino-cli core install adafruit:samd       # tested with 1.7.17
arduino-cli lib install "Adafruit Zero I2S Library" "Adafruit SleepyDog Library"
```

## Build and flash

```sh
./flash.sh m4 calibrate   # print raw sensor readings once a second
./flash.sh m4 volume      # volume sweep to find the speaker's safe max (README.md)
./flash.sh m4 test        # alarm with short waits: 30 s wet / 20 s dry
./flash.sh m4             # alarm with real sleep: 30 min / 10 min
./monitor.sh 120          # print serial output (reconnects if the port drops)
```

**The M4 drops off USB while it sleeps.** Its USB is built into the chip, and real sleep
turns it off. Consequences:
- **Flashing a sleeping board:** double-tap **RESET**. The LED pulses, and the board stays in its
  bootloader (shows up as the FEATHERBOOT drive). Then run `./flash.sh m4`. The script waits up to 60 s
  for the board to appear.
- **`test` mode fakes the sleep** with a plain delay so the serial monitor stays connected. Only the
  release build (`./flash.sh m4`) really sleeps. That build prints its first wake's log, then goes quiet on USB.

## Bring-up checklist

1. **Calibrate:** run `./flash.sh m4 calibrate`, then `./monitor.sh`. Dip the sensor in and out of water.
   Set `DRY_THRESHOLD` in the M4 section of `thirsty/config.h`. Pick a value well above the dry
   readings and below the lowest "barely touching water" reading. It starts at 150, the HUZZAH32's setting
   (where fully submerged in the tree stand read only about 208). Calibrate in the real tree water. The M4's ADC reads
   somewhat differently, so check it.
2. **Volume:** run `./flash.sh m4 volume`, then `./monitor.sh 180`. Set `maxVolume` and `volume` in `config.h` from
   what you hear. See "Speaker safety and the volume sweep" in [README.md](README.md).
3. **Logic:** run `./flash.sh m4 test`, then `./monitor.sh 120`. Dry should play and wait ~20 s. Wet should stay quiet.
   Going from dry to wet should stop the song at the next check.
4. **Song:** listen, or first run `afplay build/alarm.wav` on the Mac after `tests/run.sh unit`.
   Set the volume and tempo in `config.h`. The notes are in `thirsty/src/core/song.h`.
5. **Real sleep:** run `./flash.sh m4`, unplug USB and run from the battery. Check that a dry sensor plays
   every 10 min, and measure the sleep current with a meter in series with the battery.
6. If you change the code later, double-tap RESET before flashing (see above).
7. **Fail-safe:** with `./flash.sh m4 calibrate` running, check that the `unpowered` reading is about 0 (it must
   stay under 200). Unplug the sensor: it should read about 0, which is dry. Then, with the real alarm
   flashed, lift the sensor out of the water and check that the song plays. Repeat that lift test now and then
   while it's in use. See "Failing safe" in [README.md](README.md).

## How the sleep works

The SAMD51 goes into **standby** (RAM kept, CPU stopped). The watchdog timer wakes it about every 16 s, and the
code goes straight back to sleep until the full 10 or 30 minutes have passed. Each of those wakes lasts
microseconds. Unlike the ESP32, the program carries on where it stopped instead of rebooting. Output pins
keep their level in standby, so the amp's SD and the sensor's power stay low without extra parts.

## Battery beeps

After the song, the alarm beeps 1–10 times for 10–100% battery. Details are in [README.md](README.md#battery-beeps).
Check the reading during bring-up: the log shows `battery=...mV (..%, N beeps)`, and the voltage should match a
meter across the battery to within about 0.1 V.

## Caveats

- **Sleep current:** the Feather M4's always-on parts set a floor that the code can't lower: the regulator,
  the battery divider and especially the on-board NeoPixel, which draws roughly 1 mA even when dark. Expect
  a sleep current around a milliamp. Measure it to estimate battery life.
- **This sleep path hasn't run on hardware yet.** It uses the Adafruit SleepyDog library's SAMD51 standby
  sleep. If the board seems to stop waking up, flash `test` mode to rule out the alarm logic, and tell me
  what you see.
