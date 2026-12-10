# Thirsty Tree

A battery-powered water alarm for the Christmas tree stand. Each time it wakes, it reads a water sensor:

- **Wet:** it sleeps 30 minutes.
- **Dry:** it checks again 2 s later. If it's still dry, it plays *O Christmas Tree*, then beeps out the battery level
  (1–10 beeps = 10–100%), and sleeps 10 minutes.
  It keeps doing this until the sensor reads wet.

The sensor gets power only for the ~50 ms of each reading. The amp is powered down except while the song plays.
Both stay off while the board sleeps.

![The finished build: the water sensor glued to a wooden stick, wired to a Feather with the FeatherWing on top carrying the speaker, the MAX98357A amp and the power switch, with the battery underneath.](docs/build.jpg)

![Closer view of the stack: the FeatherWing Proto carries the speaker, the blue MAX98357A amp breakout and the slide power switch, on top of the Feather. The sensor is on a plastic strip with a metal bracket base.](docs/build-boards.jpg)

One Arduino sketch builds for three boards:
- **Adafruit ESP32-S2 Feather:** see [README-S2.md](README-S2.md). The low-power choice: under 0.1 mA asleep
  (measured), versus about 6 mA for the HUZZAH32.
- **Adafruit HUZZAH32 (ESP32-WROOM):** see [README-ESP32.md](README-ESP32.md). Works, but draws about 6 mA asleep,
  so a 350 mAh cell lasts only about 2½ days.
- **Adafruit Feather M4 Express (SAMD51):** see [README-M4.md](README-M4.md)

## Layout

| Path | What |
|---|---|
| `thirsty/config.h` | Settings and pins for each board. **Edit this one.** |
| `thirsty/src/core/` | Shared, board-independent code: sensor reading, wake logic, song data, synthesizer |
| `thirsty/src/board_esp32.cpp`, `board_m4.cpp` | Per-board code: ADC, I2S output, amp/sensor pins, sleep |
| `thirsty/src/sheet_esp32.cpp` | ESP32 and S2 only: logs each wake to the [log spreadsheet](https://docs.google.com/spreadsheets/d/1RZCgp8kiH8AOD3yU9vFG7lUnvFsNqo1OyeQ7XTvI_yc/edit?gid=0#gid=0) (see [README-ESP32.md](README-ESP32.md#google-sheet-logging)) |
| `thirsty/secrets.h` | Wi-Fi and Sheet URL, gitignored. Copy `secrets.example.h` to make it. |
| `flash.sh <esp32\|s2\|m4> [test\|calibrate\|volume\|diag\|build]` | Compile and upload (`diag`: beeps at 3 sample rates with underrun counts) |
| `monitor.sh [secs]` | Print serial output |
| `case/` | 3D-printable case for the HUZZAH32 build (STL, with a render) |
| `tests/run.sh [unit]` | Host unit tests for the shared code, then builds every board/mode combination |

## Tests

```sh
tests/run.sh          # unit tests + 15 firmware builds (3 boards x 5 modes, a few minutes)
tests/run.sh unit     # unit tests only (a few seconds)
afplay build/alarm.wav # hear exactly what the boards will play: song + battery beeps at 50%
```

The unit tests run the shared code on the Mac against a fake board. They check:
- the sensor is powered only while being read (not during the recheck wait or playback)
- the amp turns on only after audio has started and turns off before it stops
- a single dry reading doesn't trigger the song, and the wet/dry sleep times are right
- every note is in tune (zero-crossing pitch check) and ends without a click
- the melody fits whole 3/4 bars and stays in F major
- the battery voltage maps to the right number of beeps (counted in the rendered audio)
- `maxVolume` caps playback, and the volume sweep gets louder step by step with quiet announcement beeps
- fail-safe: shorted, leaking or flickering sensors sound the alarm, and a low battery warns even when wet
- Sheet logging: every Nth wake, plus every alarm and the first quiet wake after one

They can't check pin behavior during real sleep or the audio hardware. That needs a board
(see the bring-up checklist in each board's README).

## One FeatherWing for all boards

The boards use the same physical header positions for every signal, so a single wing or wiring harness
works on any of them. The printed labels differ.

There's a drawn pinout of the FeatherWing Proto with every hole labelled in `docs/wing-pinout.html`
(open it in a browser), also published at https://claude.ai/artifact/9L8awi1z4Bd97FQBGbFytp.

| Signal | Wing / header position | Feather M4 label | HUZZAH32 label (GPIO) | ESP32-S2 label (GPIO) |
|---|---|---|---|---|
| Amp Vin | BAT | BAT | BAT | BAT |
| Ground (amp, sensor −) | GND | GND | GND | GND |
| Amp BCLK | long header, TX | TX (D1) | TX (17) | TX (39) |
| Amp LRC | short header, 7th from BAT | 10 | 33 | 10 (10) |
| Amp DIN | short header, 6th from BAT | 11 | 27 | 11 (11) |
| Amp SD | short header, 9th from BAT | 6 | 32 | 6 (6) |
| Sensor + | long header, A1 | A1 | A1 (25) | A1 (17) |
| Sensor S | long header, A2 | A2 | A2 (34) | A2 (16) |
| 100 kΩ resistor | from A2 to GND, on the wing | | |
| 10 kΩ resistor | from amp SD to GND, on the wing | | |
| Power switch | en to GND (closed = off) | EN | EN | EN |

Short header order, starting at BAT: BAT, EN, USB, then M4 13/12/11/10/9/6/5/SCL/SDA =
HUZZAH32 13/12/27/33/15/32/14/SCL/SDA = S2 13/12/11/10/9/6/5/SCL/SDA. Before ordering a PCB, check this against Adafruit's pinout diagrams.

The battery voltage is read through each board's own divider (or, on the S2, its fuel-gauge chip), so it needs no wing pin. The amp
and sensor are held off during sleep on both boards, so the amp and sensor power lines need no pull resistors.
The sensor input does need one: a 100 kΩ resistor from A2 to GND, so a disconnected sensor sets off the alarm (see
[Failing safe](#failing-safe)).

**A simple build:** an Adafruit FeatherWing Proto with the MAX98357A breakout soldered flat. Add a 3-pin header or
JST socket for the sensor, the amp's screw terminal (or a 1.25 mm socket that fits the speaker's plug), and
optionally a 100 kΩ GAIN resistor on a jumper (see below).

### Power switch

A slide switch from **EN** to **GND** turns the board off: closed = off, open = on. On a three-pin slide switch, use
the middle pin and one end pin. Pulling EN low shuts down the 3.3 V regulator, which turns off the
microcontroller and the sensor.

- **The 10 kΩ from amp SD to GND is required with the switch.** The amp's power comes from BAT, which the switch
  doesn't cut. With the microcontroller off, nothing drives SD, and the breakout's own resistors would leave the
  amp **on** (a couple of mA, enough to drain a small LiPo in about a week). With the 10 kΩ, SD stays low and the amp
  stays shut down. It also stops a pop at boot, and costs about 0.3 mA only while the song plays.
- **"Off" draws a few tens of µA** (the battery-sense divider plus leakage), so a charged battery lasts months.
  USB still charges the battery with the switch off. It isn't a hard battery disconnect: unplug the battery for
  storage between seasons.

| Part on the wing | From | To |
|---|---|---|
| Slide switch | en (top header, 2nd from bat) | GND |
| 10 kΩ | amp SD (the 6/32 hole) | GND |
| 100 kΩ | A2 (sensor S) | GND (see [Failing safe](#failing-safe)) |

## Failing safe

A missed dry stand is the failure that matters. A false alarm just means "check or replace the sensor".
So anything that doesn't look like a healthy sensor sounds the alarm:

| Problem | How it's caught |
|---|---|
| Sensor unplugged, broken wire | The **100 kΩ resistor from A2 to GND** on the wing pulls the input to 0, which reads as dry, so the alarm sounds. Without the resistor, the input floats and could read "wet". **Fit the resistor.** |
| S shorted to + / 3V / BAT (corrosion, solder bridge, water on the wiring) | A powered reading above `faultHighRaw` (2500) is a fault, so the alarm sounds. Fully submerged reads about 500. |
| Something feeding the S line | Each check first reads S with the sensor **unpowered**. A healthy sensor reads about 0. Above `faultOffRaw` (200) is a fault, so the alarm sounds. |
| Glitchy readings | A dry reading is rechecked 2 s later before the song plays. A fault seen in **either** check still sounds the alarm. |
| Battery running down | At or below 15% (about 3.71 V), every wake plays a short **falling four-note warning**, even when the stand is wet. When the alarm plays, its 1–2 battery beeps say the same. |

Faults are logged as `SENSOR FAULT`. `calibrate` mode shows the unpowered reading next to the powered one.

**What software can't catch:** a dead speaker or amp, a crashed board, or moisture trapped between the sensor's
+ and S pins that looks like real water. So **test the whole chain now and then**: lift the sensor out of the
water (or unplug it) and check that the song plays within 30 minutes (one wake), or press RESET to check right away.

## Speaker safety and the volume sweep

Tiny speakers (like a 15×20 mm micro speaker) are usually 8 Ω and rated 0.5–1 W. On a LiPo, the MAX98357A
can push about 1 W into 8 Ω, so turning the volume all the way up can overdrive one. Two settings in
`thirsty/config.h` control this:
- `volume` is the normal level. It's set to **1.0**: on 2026-12-06 the sweep from 0.3 to 1.0 sounded clean at
  every step on the 15×20 mm speaker (with the battery connected).
- `maxVolume` is a hard cap: playback never goes above it, whatever `volume` says. It's **1.0** for this
  speaker. Lower it before using a different or more fragile speaker, and run the sweep again.

**Finding the safe maximum:**
1. Check the speaker's rating on the speaker itself or its listing, or measure it with a multimeter: a reading of
   ~7 Ω means an 8 Ω speaker, and ~3.5 Ω means a 4 Ω one. Mount the speaker the way it will finally sit,
   because a loose speaker buzzes sooner.
2. Run `./flash.sh <board> volume` and then `./monitor.sh 180`. After 3 s, the board steps up from the current
   `volume` to 1.0 in 0.1 steps. Each step is N quiet beeps followed by the song's first line at volume N/10
   (3 beeps = 0.3). The log names each step too. Keep the battery plugged in.
   It runs once and then goes quiet. Press RESET to run it again, or unplug if anything sounds bad.
3. Note the first step that buzzes, rattles or sounds harsh or distorted. Buzzing means the cone is moving too far, and
   it's the warning before damage. Set `maxVolume` one or two steps below that step, and `volume`
   at or below `maxVolume`.
4. **Optional hardware cap:** the amp's GAIN pin sets its maximum output. Unconnected gives 9 dB (~1 W max into 8 Ω).
   Tied to Vin gives 6 dB. Tied to Vin through a 100 kΩ resistor gives 3 dB (~0.4 W max).
   At 3 dB, even a bug can't overdrive a 0.5 W speaker. If you change GAIN, run the sweep again.

## Battery beeps

About a second after the song, the alarm beeps once per 10% of battery: 1 beep means 1–10%, 10 beeps means 91–100%.
The percentage comes from the battery voltage read at the start of the wake, before the amp loads the battery,
using a typical LiPo discharge curve (3.30 V = 0%, 3.84 V = 50%, 4.20 V = 100%). It's only an estimate, so
treat 1–2 beeps as "charge it soon". To turn the beeps off, set `batteryBeeps` to `false` in `thirsty/config.h`.
The serial log prints the voltage, percentage and beep count on every wake.

**Always test audio with the battery connected.** The amp runs from the BAT pin. With USB but no battery, BAT
carries the charger chip's output, which can't supply the amp's current bursts. The amp then clicks and buzzes at the
start of notes, at random. The battery reading in that state is the charger's output too (expect 10 beeps).
