# Thirsty Tree on the Adafruit HUZZAH32 (ESP32-WROOM)

## Parts

- Adafruit HUZZAH32 (ESP32 Feather)
- MAX98357A I2S amp breakout and a 4–8 Ω speaker
- Resistive water sensor (SL067-style, pins S / + / −)
- LiPo battery in the JST jack

## Wiring

| From | HUZZAH32 pin (silkscreen) | GPIO | Notes |
|---|---|---|---|
| Amp **Vin** | **BAT** (needs the battery plugged in, even on USB; see below) | – | Battery voltage is fine for the amp. |
| Amp **GND** | **GND** | – | |
| Amp **BCLK** | **TX** | 17 | |
| Amp **LRC** | **33** | 33 | |
| Amp **DIN** | **27** | 27 | |
| Amp **SD** | **32** | 32 | High = amp on. Held low during deep sleep. |
| Amp **GAIN** | not connected | – | 9 dB. Tie to GND for 12 dB if it's too quiet. |
| Speaker | amp **+ / −** (screw terminal; see below for a speaker with a plug) | – | |
| Sensor **+** | **A1** | 25 | Powered only while reading. Held low during deep sleep. |
| Sensor **S** | **A2** | 34 | Analog input (ADC1). |
| 100 kΩ resistor | **A2** to **GND** | – | Required: makes an unplugged sensor read dry, so it sets off the alarm. |
| 10 kΩ resistor | amp **SD** to **GND** | – | Keeps the amp off while the board is off (power switch). |
| Power switch | **EN** to **GND** | – | Slide switch, closed = off. See "Power switch" in [README.md](README.md#power-switch). |
| Sensor **−** | **GND** | – | |

These are the same physical header positions the Feather M4 uses, so one wing or harness
fits both boards (see "One FeatherWing for both boards" in [README.md](README.md)). LRC, DIN and SD are on the
short header (27, 33, 32). BCLK is TX on the long header. The sensor pins are A1 and A2. Why these pins:
- They match the M4's fixed I2S pins position for position.
- SD and sensor power are on RTC-capable pins, so they can be **held low through deep sleep**.
  Otherwise they'd float, and the amp's on-board pull-up on SD would switch it on.
- The sensor and battery read through ADC1, which keeps working while Wi-Fi is on (ADC2 doesn't).
- None of these are boot strapping pins (0, 2, 5, 12, 15) or the LED (13). TX (GPIO17) is free: the USB
  serial uses GPIO1/3.

**Keep the battery plugged in, even on the bench.** With USB but no battery, BAT carries the charger chip's
output, which can't supply the amp's current bursts. The amp clicks and buzzes at random note starts,
which sounds like a digital glitch or a bad speaker but is neither.

**A speaker with a tiny plug:** micro speakers often come with a 1.25 mm-pitch plug (Molex PicoBlade, "JST 1.25").
The amp has a screw terminal instead. Either cut the plug off, leaving as much wire as you can, strip ~5 mm and screw
the wires in, or buy a matching pigtail so the speaker stays swappable. Polarity doesn't matter for a single speaker.

## Toolchain (one time; already set up on this Mac)

```sh
brew install arduino-cli
arduino-cli config add board_manager.additional_urls \
  https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core update-index
arduino-cli core install esp32:esp32        # tested with 3.3.12
```

No extra libraries are needed. If `/dev/cu.usbserial-*` doesn't appear when the board is
plugged in, install the Silicon Labs CP210x driver.

## Build and flash

```sh
./flash.sh esp32 calibrate   # print raw sensor readings once a second
./flash.sh esp32 volume      # volume sweep to find the speaker's safe max (README.md)
./flash.sh esp32 test        # alarm with short sleeps: 30 s wet / 20 s dry
./flash.sh esp32             # alarm with real sleep times: 30 min / 10 min
./monitor.sh 120             # print serial output for 120 s
```

The HUZZAH32's USB-serial chip stays connected while the ESP32 sleeps. So flashing works
at any time (auto-reset wakes the board), and `monitor.sh` keeps printing across wakes.
Each wake prints the sensor value, the battery voltage and what it decided.

## Bring-up checklist

1. **Calibrate:** run `./flash.sh esp32 calibrate`, then `./monitor.sh`. Dip the sensor in and out of water.
   Set `DRY_THRESHOLD` in the ESP32 section of `thirsty/config.h`: a reading below it counts as dry.
   It's set to **150**. **Calibrate in the real tree-stand water, not a cup of tap water.** In a cup on
   2026-12-06 the sensor read dry about 0, barely touching 176, and fully submerged 450–550. Fully submerged
   in the tree stand it read only about **208**, so thresholds of 250 and 330 both gave false alarms. Tree
   water may also change over the season (sap, preservative, top-ups), so check the `sensor=` reading
   now and then with `./monitor.sh`. Calibrate again if you change the sensor or its wiring, or if it starts
   giving false alarms. These sensors read lower as their traces corrode.
2. **Volume:** run `./flash.sh esp32 volume`, then `./monitor.sh 180`. Set `maxVolume` and `volume` in `config.h` from
   what you hear. See "Speaker safety and the volume sweep" in [README.md](README.md).
3. **Logic:** run `./flash.sh esp32 test`, then `./monitor.sh 120`. Dry should play and wake ~20 s later.
   Wet should stay quiet. Going from dry to wet should stop the song at the next wake.
4. **Song:** listen for wrong notes, or first run `afplay build/alarm.wav` on the Mac after `tests/run.sh unit`.
   Set the volume and tempo in `config.h` (`volume`, `bpm`). The notes are in `thirsty/src/core/song.h`.
5. **Sleep current:** measure on battery only, with a meter in series with the battery. The amp and
   sensor should draw nothing while the board sleeps.
6. Flash the real version with `./flash.sh esp32`.
7. **Fail-safe:** with `./flash.sh esp32 calibrate` running, check that the `unpowered` reading is about 0 (it must
   stay under 200). Unplug the sensor: it should read about 0, which is dry. Then, with the real alarm
   flashed, lift the sensor out of the water and check that the song plays. Repeat that lift test now and then
   while it's in use. See "Failing safe" in [README.md](README.md).

## Battery beeps

After the song, the alarm beeps 1–10 times for 10–100% battery. Details are in [README.md](README.md#battery-beeps).
Check the reading during bring-up: the log shows `battery=...mV (..%, N beeps)`, and the voltage should match a
meter across the battery to within about 0.1 V.

## Google Sheet logging

After each wake (after the song, so the alarm is never delayed), the board joins Wi-Fi and POSTs one
JSON row to the Apps Script web app, which appends it to the [log spreadsheet](https://docs.google.com/spreadsheets/d/1RZCgp8kiH8AOD3yU9vFG7lUnvFsNqo1OyeQ7XTvI_yc/edit?gid=0#gid=0). Test builds (`./flash.sh esp32 test`) log too, every 20–30 s,
which is a quick way to check it:

```json
{"batRaw":3987,"batPct":82,"waterSensor":208,"alert":0,"other":""}
```

- No `time`: the board has no clock across deep sleep, so the Apps Script stamps each row.
- `batRaw` is the battery in millivolts, `waterSensor` is the reading the decision used (the recheck if
  there was one), and `alert` is 1 if the alarm sounded (dry or sensor fault).
- It's best effort: one try, Wi-Fi timeout 10 s, HTTP timeout 10 s, no retries. A failure only costs
  that row. Serial shows `sheet: logged 302 (...ms)` or `sheet: failed ...`.
- Apps Script answers the POST with a 302 redirect after `doPost` has run. The board doesn't follow
  it, which saves a second TLS connection, and counts 302 as success.

**Setup:** copy `thirsty/secrets.example.h` to `thirsty/secrets.h` and fill in `WIFI_SSID`, `WIFI_PASSWORD`
and `SHEET_URL` (the deployment's `/exec` URL). It's gitignored. Without it the alarm builds and runs
as before with no logging. If you redeploy the script as a *new* deployment, its URL changes; editing
the existing deployment to a new version keeps it.

**Battery cost:** a logged wake takes about 5 s with the radio at ~100+ mA, roughly 0.15 mAh, or about 7–10
mAh/day at one row per 30 minutes. On the HUZZAH32 that's small next to its ~145 mAh/day sleep draw (see
Caveats). `LOG_EVERY_N_WAKES` in `config.h` logs only every Nth wake, plus every alarm and the first quiet
wake after one. Delete `secrets.h` to turn logging off.

## Caveats

- **Sleep current: about 6 mA, measured 2026-12-09.** That empties a 350 mAh cell in about 2½ days, which matches
  the logged battery curve. It's the board, not the firmware or the wing:
  - it read 6 mA with the wing removed, and with a sketch that does nothing but deep sleep;
  - holding EN low (the power switch) drops it to 0, so the draw is on the 3.3 V rail, most likely the CP2104
    USB-serial chip, which the ESP32 can't switch off.

  For battery use, prefer the ESP32-S2 Feather ([README-S2.md](README-S2.md)). On this board, the options are a
  much bigger battery, or a TPL5111 timer driving EN so the board is fully off between wakes.
- **Wake = reboot:** ESP32 deep sleep restarts the program on every wake. That's fine here, since nothing
  needs to be remembered between wakes.
