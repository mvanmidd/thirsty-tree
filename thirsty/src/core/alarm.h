// The alarm's behavior, independent of the board. Each board supplies a Board
// implementation (src/board_*.cpp); tests supply a fake one.
#pragma once
#include <stddef.h>
#include <stdint.h>

struct Note;   // song.h

struct Config {
  int dryThreshold;        // raw ADC (0-4095); a reading below this is dry
  uint32_t wetSleepS;
  uint32_t drySleepS;
  uint32_t recheckMs;      // a dry reading must repeat after this long before we play
  uint32_t settleMs;       // sensor power-on to first ADC sample
  uint32_t sampleRate;
  float volume;            // 0.0-1.0
  float maxVolume;         // hard cap: volume is clamped to this (find it with the volume sweep)
  float bpm;
  bool batteryBeeps;       // after the song, beep 1-10 times for 10-100% battery
  // Fail-safe checks: a reading that can't come from a healthy sensor sounds the alarm.
  int faultHighRaw;        // powered reading above this = S shorted to + / 3V / BAT
  int faultOffRaw;         // unpowered reading above this = leakage into S from somewhere
  int lowBatteryPercent;   // at or below this, warn on every wake (even when wet)
};

class Board {
 public:
  virtual ~Board() {}
  virtual void sensorPower(bool on) = 0;
  virtual int adcRead() = 0;                        // one raw sensor sample
  virtual int batteryMv() = 0;
  virtual void delayMs(uint32_t ms) = 0;
  virtual void log(const char *line) = 0;
  virtual bool audioBegin(uint32_t sampleRate) = 0;
  virtual void ampEnable(bool on) = 0;
  virtual void audioWrite(const int16_t *mono, size_t n) = 0;   // blocks until queued
  virtual void audioEnd() = 0;
  // Diagnostics (optional): DMA underruns since the last reset; -1 = not supported.
  virtual void audioResetStats() {}
  virtual long audioUnderruns() { return -1; }
};

struct Result {
  int firstRaw;
  int secondRaw;           // -1 if there was no recheck
  int offRaw;              // sensor input with the sensor unpowered (first check)
  bool dry;                // the (last) powered reading was below dryThreshold
  bool fault;              // either check looked like a broken/shorted sensor
  bool alarm;              // dry or fault: the song played (or tried to)
  bool played;
  bool lowBattery;
  bool warned;             // played the low-battery warning (only when no alarm)
  int batteryMv;
  uint32_t sleepS;
};

// Powers the sensor, takes the median of 9 samples, powers it off again.
int readSensor(Board &b, const Config &c);
// LiPo state of charge (0-100) from resting cell voltage, by a typical discharge curve.
int batteryPercent(int mv);
// 1-10 beeps: 1-10% -> 1, 11-20% -> 2, ..., 91-100% -> 10 (0% still gets 1).
int batteryBeepCount(int percent);
// Fills out[] with a pause then `count` beeps as notes; returns how many notes. out needs 1 + 2*10.
size_t makeBeeps(int count, Note *out);
static const size_t MAX_BEEP_NOTES = 21;
// Reads the sensor input with the sensor unpowered (median of 9). A healthy sensor reads ~0.
int readSensorUnpowered(Board &b);
// Plays the low-battery warning (a short falling arpeggio). Returns false if audio failed.
bool playLowBatteryWarning(Board &b, const Config &c);
// Plays the song (then the battery beeps, if enabled) with the amp on only while audio is
// running. Returns false if audio failed.
bool playSong(Board &b, const Config &c, int batteryMv);
// The volume actually used for playback: volume clamped to [0, maxVolume] and [0, 1].
float effectiveVolume(const Config &c);

// Volume sweep (./flash.sh <board> volume): for step firstStep..steps, announce the step with that
// many quiet beeps, then play the song's first line at volume step/steps. Ignores maxVolume on purpose,
// since its job is to find it. Amp on only while audio runs.
static const float SWEEP_BEEP_VOLUME = 0.1f;
void volumeSweep(Board &b, const Config &c, int firstStep, int steps);

// Audio diagnostic (./flash.sh <board> diag): the same 5 beeps at each sample rate in
// DIAG_RATES, one audio session per rate, logging DMA underruns during the beeps.
static const uint32_t DIAG_RATES[] = {22050, 44100, 48000};
static const int DIAG_SETS = sizeof(DIAG_RATES) / sizeof(DIAG_RATES[0]);
void audioDiagnostics(Board &b, const Config &c);

// One wake: read (unpowered and powered), recheck if it looks dry or faulty, and sound the
// alarm if it's still dry, or if either check saw a fault. Otherwise warn if the battery is low.
// Returns how long to sleep. Leaves the sensor and amp powered off.
Result runOnce(Board &b, const Config &c);

// Whether this wake goes to the Google Sheet: every `every`th wake (wake 0, the first after
// power-on or a flash, always logs), plus any wake that alarms or whose alarm state differs
// from the last logged one, so the start and end of each dry spell are always recorded.
bool shouldLog(uint32_t wake, int every, bool alarm, bool lastLoggedAlarm);
