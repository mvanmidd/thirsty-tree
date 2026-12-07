# Handoff: Battery "dry water" alarm that plays O Christmas Tree

**For the agent picking this up:** this file holds the goal, hardware, wiring, the design decisions made so far, open questions to check on real hardware, and a first draft of `code.py` plus a calibration script. No code here has been run on hardware yet, so treat it as a draft and verify it.

---

## 1. Goal

- An Adafruit **Feather ESP32-S3** (Mark owns a Feather ESP32-S3 Reverse TFT; any ESP32-S3 Feather should work) runs **CircuitPython** on a LiPo battery.
- It reads a resistive **water sensor** (Solu SL067 or similar: the common red board with exposed parallel traces and S / + / − pins, rated 3–5 V, < 20 mA).
- **Behavior:**
  - **Wet:** deep sleep for **30 min**, then check again.
  - **Dry:** play *O Christmas Tree* through a **MAX98357A** I2S amp, deep sleep for **10 min**, check again, and keep playing every 10 min until the sensor reads wet. Then go back to 30-min polling.
- **Battery life matters.** The board deep-sleeps between checks, and the sensor and amp should draw as close to zero as possible while it sleeps.

This needs no stored state. Every wake reads the sensor and picks the sleep length from that one reading (10 min if dry, 30 min if wet), so the dry/wet loop takes care of itself.

---

## 2. Wiring

| From | To (Feather) | Notes |
|---|---|---|
| MAX98357A **Vin** | **BAT** (on battery) or USB | BAT is ~3.7–4.2 V, which is fine for this amp. USB is only live when plugged in. |
| MAX98357A **GND** | GND | |
| MAX98357A **BCLK** | **D9** | |
| MAX98357A **LRC** | **D10** | |
| MAX98357A **DIN** | **D11** | |
| MAX98357A **SD** | **D5** | Driven low = amp shut down. Driven high = on (L+R mix). See §4. |
| MAX98357A **GAIN** | unconnected | 9 dB. Tie to GND for 12 dB if it's too quiet. |
| Speaker | amp + / − | 4–8 Ω |
| Sensor **+** | **D12** (GPIO used as a switched supply) | Powered only during a reading. This saves battery **and** slows electrolytic corrosion of the traces. |
| Sensor **−** | GND | |
| Sensor **S** | **A0** | Analog in. ESP32-S3 ADC tops out around 3.1 V. That's fine because the sensor is fed 3.3 V. |

Choosing pins: any free GPIO works for the I2S lines and the switches. A0 is on ADC2 on the S3. That's fine here because Wi-Fi is never turned on. Don't add Wi-Fi without moving the sensor to an ADC1 pin.

---

## 3. Files to put on CIRCUITPY

1. `calibrate.py`: run it once (rename it to `code.py` temporarily) to get the dry and wet readings.
2. `code.py`: the alarm itself.

Requires CircuitPython 9.x or later. `synthio`, `audiobusio`, `audiomixer` and `alarm` are all built in on ESP32-S3, so there are no libraries to install.

---

## 4. Open items to verify on real hardware (please check these)

1. **Amp SD pin during deep sleep.** The draft holds SD low through deep sleep with `preserve_dios=` on `alarm.exit_and_deep_sleep_until_alarms` (espressif port, CircuitPython 8.1+, if I have it right). Check two things: that the argument exists in the installed version, and that amp current really drops to ~µA while asleep. If it doesn't, the fallbacks are:
   - a pull-down resistor on SD (check the Adafruit MAX98357A guide for the breakout's onboard SD pull-up value, and pick a pull-down strong enough to beat it), or
   - a P-MOSFET or load switch on the amp's Vin, controlled by a GPIO.
2. **Sensor GPIO during sleep.** Confirm D12 doesn't float high during deep sleep and power the sensor. Same `preserve_dios` treatment, or a pull-down.
3. **Reverse TFT board only:** the TFT and its backlight draw current. In deep sleep the display should be unpowered. Confirm by measurement, and if needed drive `board.TFT_I2C_POWER` low and hold it.
4. **Deep sleep current.** Measure on battery with a meter or PPK2. **Important:** when USB is connected to a computer, CircuitPython only *fakes* deep sleep (it keeps USB alive and does a soft restart). Real current numbers have to come from a battery-only setup.
5. **Dry threshold.** Set it from `calibrate.py` readings, not from the placeholder.
6. **Melody.** The tune was written down by ear and hasn't been checked against sheet music. The middle section ("Not only green in summer's time…") is the most likely place for a wrong note. It's easy to fix in the note list.

---

## 5. calibrate.py

```python
# Print raw sensor readings. Dip the sensor in and out of water to find dry vs wet values.
import time, board, analogio, digitalio

pwr = digitalio.DigitalInOut(board.D12)
pwr.switch_to_output(value=False)
sig = analogio.AnalogIn(board.A0)

while True:
    pwr.value = True
    time.sleep(0.05)                      # let it settle
    vals = sorted(sig.value for _ in range(9))
    pwr.value = False
    print("median raw:", vals[4], " (0-65535)")
    time.sleep(1)
```

On this sensor type, the reading should be near 0 when dry and climb as more of the traces are wet. Set `DRY_THRESHOLD` well above the dry noise floor and below the lowest "just touching water" reading.

---

## 6. code.py (draft)

```python
# Dry-water alarm: poll every 30 min; while dry, play O Christmas Tree every 10 min.
# Adafruit Feather ESP32-S3 + MAX98357A (I2S) + resistive water sensor (Solu SL067-type).
import time
import math
import array
import board
import alarm
import analogio
import digitalio

# ---------- config ----------
WET_SLEEP_S = 30 * 60
DRY_SLEEP_S = 10 * 60
DRY_THRESHOLD = 3000        # PLACEHOLDER - set from calibrate.py (raw 0-65535)
VOLUME = 0.3                # 0.0-1.0
BPM = 100
SAMPLE_RATE = 22050

SENSOR_PWR = board.D12
SENSOR_SIG = board.A0
AMP_SD = board.D5
I2S_BCLK, I2S_LRC, I2S_DIN = board.D9, board.D10, board.D11


# ---------- sensor ----------
def read_sensor():
    pwr = digitalio.DigitalInOut(SENSOR_PWR)
    pwr.switch_to_output(value=True)
    time.sleep(0.05)
    sig = analogio.AnalogIn(SENSOR_SIG)
    vals = sorted(sig.value for _ in range(9))
    sig.deinit()
    pwr.value = False
    pwr.deinit()
    return vals[4]


# ---------- music ----------
# (midi note, beats), 3/4 time, F major, None = rest. Transcribed by ear.
A = [
    (60, 1),
    (65, .75), (65, .25), (65, 1.5), (67, .5),
    (69, .75), (69, .25), (69, 1.5), (69, .5),
    (67, .5), (69, .5), (70, 1), (64, 1),
    (67, 1), (65, 1),
]
B = [
    (72, 1),
    (72, .5), (69, .5), (74, 1.5), (72, .5),
    (72, .5), (70, .5), (70, 1),
    (70, 1),
    (70, .5), (67, .5), (72, 1.5), (70, .5),
    (70, .5), (69, .5), (69, 1),
]
SONG = A + [(None, 1)] + A + [(None, 1)] + B + A + [(None, 1)]   # ~30 s


def play_song():
    # Imported here so wet wakes skip the audio setup entirely
    import audiobusio, audiomixer, synthio

    sd = digitalio.DigitalInOut(AMP_SD)
    sd.switch_to_output(value=True)              # amp on
    time.sleep(0.01)

    audio = audiobusio.I2SOut(bit_clock=I2S_BCLK, word_select=I2S_LRC, data=I2S_DIN)
    mixer = audiomixer.Mixer(sample_rate=SAMPLE_RATE, channel_count=1, buffer_size=2048)
    synth = synthio.Synthesizer(sample_rate=SAMPLE_RATE)
    audio.play(mixer)
    mixer.voice[0].play(synth)
    mixer.voice[0].level = VOLUME

    n = 256
    sine = array.array("h", [int(28000 * math.sin(2 * math.pi * i / n)) for i in range(n)])
    env = synthio.Envelope(attack_time=0.01, decay_time=0.25,
                           sustain_level=0.6, release_time=0.15)
    beat = 60 / BPM

    for midi, beats in SONG:
        dur = beats * beat
        if midi is None:
            time.sleep(dur)
            continue
        note = synthio.Note(synthio.midi_to_hz(midi), waveform=sine, envelope=env)
        synth.press(note)
        time.sleep(dur * 0.9)
        synth.release(note)
        time.sleep(dur * 0.1)

    time.sleep(0.3)                              # let the release tail finish
    audio.stop()
    audio.deinit()
    sd.value = False                             # amp off
    sd.deinit()


# ---------- main (runs once per wake) ----------
raw = read_sensor()
is_dry = raw < DRY_THRESHOLD
print("raw:", raw, "dry:", is_dry)

if is_dry:
    play_song()
    sleep_s = DRY_SLEEP_S
else:
    sleep_s = WET_SLEEP_S

# Hold amp SD and sensor power LOW through deep sleep (verify - see section 4.1/4.2)
sd_hold = digitalio.DigitalInOut(AMP_SD)
sd_hold.switch_to_output(value=False)
pwr_hold = digitalio.DigitalInOut(SENSOR_PWR)
pwr_hold.switch_to_output(value=False)

wake = alarm.time.TimeAlarm(monotonic_time=time.monotonic() + sleep_s)
alarm.exit_and_deep_sleep_until_alarms(wake, preserve_dios=[sd_hold, pwr_hold])
```

---

## 7. Test plan

1. Run `calibrate.py` and set `DRY_THRESHOLD`.
2. On USB, set the sleep times short (`DRY_SLEEP_S = 20`, `WET_SLEEP_S = 30`) and check the logic in the serial console: dry plays and wakes ~20 s later, wet stays silent, and going dry → wet stops the song at the next wake.
3. Check the song by ear and fix any wrong notes.
4. Unplug USB, run on battery, and measure sleep current (§4). Fix SD, sensor or TFT leakage if any shows up.
5. Put the real sleep times back.

## 8. Nice-to-haves (not required)

- **Low-battery handling:** if the Feather has a MAX17048 fuel gauge (most ESP32-S3 Feathers do), skip the song or sleep longer when the cell is low.
- **Avoid false alarms:** require two dry readings in a row (one quick re-check a few seconds later) before playing.
- **Sensor lifespan:** these exposed-trace sensors corrode even when powered only briefly. If it dies within a season, swap in a stainless-probe or capacitive non-contact sensor. The rest of the design stays the same.
