# Thirsty Tree

A battery-powered water alarm for the Christmas tree stand. Each time it wakes, it reads a water sensor:

- **Wet:** it sleeps 30 minutes.
- **Dry:** it checks again 2 s later. If it's still dry, it plays *O Christmas Tree*, then beeps out the battery level
  (1–10 beeps = 10–100%), and sleeps 10 minutes.
  It keeps doing this until the sensor reads wet.

The sensor gets power only for the ~50 ms of each reading. The amp is powered down except while the song plays.
Both stay off while the board sleeps.

One Arduino sketch builds for two boards:
- **Adafruit HUZZAH32 (ESP32-WROOM):** see [README-ESP32.md](README-ESP32.md)
- **Adafruit Feather M4 Express (SAMD51):** see [README-M4.md](README-M4.md)

## Layout

| Path | What |
|---|---|
| `thirsty/config.h` | Settings and pins for each board. **Edit this one.** |
| `thirsty/src/core/` | Shared, board-independent code: sensor reading, wake logic, song data, synthesizer |
| `thirsty/src/board_esp32.cpp`, `board_m4.cpp` | Per-board code: ADC, I2S output, amp/sensor pins, sleep |
| `flash.sh <esp32\|m4> [test\|calibrate\|volume\|diag\|build]` | Compile and upload (`diag`: beeps at 3 sample rates with underrun counts) |
| `monitor.sh [secs]` | Print serial output |
| `tests/run.sh [unit]` | Host unit tests for the shared code, then builds every board/mode combination |

## Tests

```sh
tests/run.sh          # unit tests + 6 firmware builds (~1 min)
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

They can't check pin behavior during real sleep or the audio hardware. That needs a board
(see the bring-up checklist in each board's README).

## One FeatherWing for both boards

The two boards use the same physical header positions for every signal, so a single wing or wiring harness
works on either. The printed labels differ.

There's a drawn pinout of the FeatherWing Proto with every hole labelled in `docs/wing-pinout.html`
(open it in a browser), also published at https://claude.ai/artifact/9L8awi1z4Bd97FQBGbFytp.

| Signal | Wing / header position | Feather M4 label | HUZZAH32 label (GPIO) |
|---|---|---|---|
| Amp Vin | BAT | BAT | BAT |
| Ground (amp, sensor −) | GND | GND | GND |
| Amp BCLK | long header, TX | TX (D1) | TX (17) |
| Amp LRC | short header, 7th from BAT | 10 | 33 |
| Amp DIN | short header, 6th from BAT | 11 | 27 |
| Amp SD | short header, 9th from BAT | 6 | 32 |
| Sensor + | long header, A1 | A1 | A1 (25) |
| Sensor S | long header, A2 | A2 | A2 (34) |

Short header order, starting at BAT: BAT, EN, USB, then M4 13/12/11/10/9/6/5/SCL/SDA =
HUZZAH32 13/12/27/33/15/32/14/SCL/SDA. Before ordering a PCB, check this against Adafruit's pinout diagrams.

The battery voltage is read through each board's own internal divider, so it needs no wing pin. The amp
and sensor are held off during sleep on both boards, so no pull resistors are needed.

**A simple build:** an Adafruit FeatherWing Proto with the MAX98357A breakout soldered flat. Add a 3-pin header or
JST socket for the sensor, the amp's screw terminal (or a 1.25 mm socket that fits the speaker's plug), and
optionally a 100 kΩ GAIN resistor on a jumper (see below).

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
