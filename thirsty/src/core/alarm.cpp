#include "alarm.h"
#include <stdio.h>
#include "song.h"
#include "synth.h"

static int median9(Board &b) {
  int v[9];
  for (int i = 0; i < 9; i++) v[i] = b.adcRead();
  for (int i = 1; i < 9; i++)
    for (int j = i; j > 0 && v[j - 1] > v[j]; j--) { int t = v[j]; v[j] = v[j - 1]; v[j - 1] = t; }
  return v[4];
}

int readSensor(Board &b, const Config &c) {
  b.sensorPower(true);
  b.delayMs(c.settleMs);
  int v = median9(b);
  b.sensorPower(false);   // powered only while reading: saves battery and slows corrosion
  return v;
}

int readSensorUnpowered(Board &b) {
  b.sensorPower(false);
  return median9(b);
}

static void writeSilence(Board &b, uint32_t samples) {
  static int16_t zeros[256] = {0};
  while (samples) {
    size_t n = samples < 256 ? samples : 256;
    b.audioWrite(zeros, n);
    samples -= n;
  }
}

int batteryPercent(int mv) {
  // Resting LiPo voltage -> % charge (typical single-cell curve).
  static const int MV[] = {3300, 3610, 3690, 3730, 3770, 3800, 3840, 3870, 3950, 4020, 4110, 4200};
  static const int PCT[] = {0, 5, 10, 20, 30, 40, 50, 60, 70, 80, 90, 100};
  const int N = sizeof(MV) / sizeof(MV[0]);
  if (mv <= MV[0]) return 0;
  if (mv >= MV[N - 1]) return 100;
  int i = 1;
  while (mv > MV[i]) i++;
  return PCT[i - 1] + (PCT[i] - PCT[i - 1]) * (mv - MV[i - 1]) / (MV[i] - MV[i - 1]);
}

int batteryBeepCount(int percent) {
  int n = (percent + 9) / 10;
  return n < 1 ? 1 : n > 10 ? 10 : n;
}

size_t makeBeeps(int count, Note *out) {
  // Beats are at the song's tempo (100 BPM: 1 beat = 0.6 s).
  size_t k = 0;
  out[k++] = {0, 1.5f};                    // pause after the song
  for (int i = 0; i < count && i < 10; i++) {
    out[k++] = {81, 0.25f};                // A5, 0.15 s
    out[k++] = {0, 0.5f};                  // 0.3 s gap: easy to count
  }
  return k;
}

float effectiveVolume(const Config &c) {
  float v = c.volume < c.maxVolume ? c.volume : c.maxVolume;
  return v < 0 ? 0 : v > 1 ? 1 : v;
}

static void render(Board &b, const Config &c, const Note *notes, size_t count, float volume) {
  SongPlayer player(notes, count, c.bpm, c.sampleRate, volume);
  int16_t buf[256];
  size_t n;
  while ((n = player.render(buf, 256)) > 0) b.audioWrite(buf, n);
}

// One audio session: notes, then (if beepCount > 0) that many battery beeps.
static bool playSession(Board &b, const Config &c, const Note *notes, size_t count, int beepCount) {
  if (!b.audioBegin(c.sampleRate)) {
    b.log("audio init failed");
    return false;
  }
  writeSilence(b, c.sampleRate / 20);      // clocks running before the amp turns on: less pop
  b.ampEnable(true);
  writeSilence(b, c.sampleRate / 20);
  render(b, c, notes, count, effectiveVolume(c));
  if (beepCount > 0) {
    Note beeps[MAX_BEEP_NOTES];
    render(b, c, beeps, makeBeeps(beepCount, beeps), effectiveVolume(c));
  }
  writeSilence(b, c.sampleRate * 3 / 10);  // flush DMA/FIFO before the amp goes off
  b.ampEnable(false);
  b.audioEnd();
  return true;
}

bool playSong(Board &b, const Config &c, int batteryMv) {
  return playSession(b, c, SONG, SONG_LEN,
                     c.batteryBeeps ? batteryBeepCount(batteryPercent(batteryMv)) : 0);
}

bool playLowBatteryWarning(Board &b, const Config &c) {
  return playSession(b, c, LOW_BATTERY_WARNING, LOW_BATTERY_WARNING_LEN, 0);
}

void volumeSweep(Board &b, const Config &c, int firstStep, int steps) {
  char line[96];
  if (!b.audioBegin(c.sampleRate)) {
    b.log("audio init failed");
    return;
  }
  writeSilence(b, c.sampleRate / 20);
  b.ampEnable(true);
  for (int step = firstStep < 1 ? 1 : firstStep; step <= steps; step++) {
    float vol = (float)step / steps;
    int hundredths = step * 100 / steps;   // integer formatting: the M4's printf has no %f
    snprintf(line, sizeof line, "step %d/%d: volume %d.%02d  (listen for buzz/rattle/harshness)",
             step, steps, hundredths / 100, hundredths % 100);
    b.log(line);
    Note beeps[MAX_BEEP_NOTES];
    render(b, c, beeps, makeBeeps(step, beeps), SWEEP_BEEP_VOLUME);
    writeSilence(b, c.sampleRate / 2);
    render(b, c, FIRST_LINE, FIRST_LINE_LEN, vol);
    writeSilence(b, c.sampleRate * 3 / 2);
  }
  writeSilence(b, c.sampleRate * 3 / 10);
  b.ampEnable(false);
  b.audioEnd();
  b.log("sweep done: set maxVolume in config.h one or two steps below the first bad one");
}

void audioDiagnostics(Board &b, const Config &c) {
  char line[96];
  for (int set = 0; set < DIAG_SETS; set++) {
    Config rc = c;
    rc.sampleRate = DIAG_RATES[set];
    snprintf(line, sizeof line, "set %d/%d: %lu Hz, 5 beeps", set + 1, DIAG_SETS,
             (unsigned long)rc.sampleRate);
    b.log(line);
    if (!b.audioBegin(rc.sampleRate)) {
      b.log("  audio init failed");
      continue;
    }
    writeSilence(b, rc.sampleRate / 10);
    b.ampEnable(true);
    writeSilence(b, rc.sampleRate / 5);
    b.audioResetStats();   // the DMA queue is full by now: count only underruns during the beeps
    Note beeps[MAX_BEEP_NOTES];
    render(b, rc, beeps, makeBeeps(5, beeps), effectiveVolume(rc));
    long under = b.audioUnderruns();
    writeSilence(b, rc.sampleRate * 3 / 10);
    b.ampEnable(false);
    b.audioEnd();
    if (under < 0) snprintf(line, sizeof line, "  done (underrun count not available on this board)");
    else snprintf(line, sizeof line, "  done: %ld DMA underruns during the beeps", under);
    b.log(line);
    b.delayMs(2500);
  }
  b.log("diag done: which sets buzzed?");
}

struct Check {
  int off, on;
  bool dry, fault;
};

static Check check(Board &b, const Config &c) {
  Check k;
  k.off = readSensorUnpowered(b);
  k.on = readSensor(b, c);
  k.dry = k.on < c.dryThreshold;
  k.fault = k.off > c.faultOffRaw || k.on > c.faultHighRaw;
  return k;
}

static const char *verdict(const Check &k) {
  return k.fault ? "SENSOR FAULT" : k.dry ? "DRY" : "wet";
}

Result runOnce(Board &b, const Config &c) {
  char line[112];
  b.ampEnable(false);
  Result r{};
  r.secondRaw = -1;
  Check k = check(b, c);
  r.firstRaw = k.on;
  r.offRaw = k.off;
  r.dry = k.dry;
  r.fault = k.fault;
  r.batteryMv = b.batteryMv();   // read at rest, before the amp loads the battery
  int pct = batteryPercent(r.batteryMv);
  r.lowBattery = pct <= c.lowBatteryPercent;
  snprintf(line, sizeof line, "sensor=%d (unpowered %d) battery=%dmV (%d%%, %d beeps) -> %s%s",
           k.on, k.off, r.batteryMv, pct, batteryBeepCount(pct), verdict(k),
           k.dry || k.fault ? "?" : "");
  b.log(line);

  if (k.dry || k.fault) {
    // Recheck, so one glitchy dry reading doesn't play the song. A fault seen in either
    // check still sounds the alarm: missing a real problem is worse than a false alarm.
    b.delayMs(c.recheckMs);
    Check k2 = check(b, c);
    r.secondRaw = k2.on;
    r.dry = k2.dry;
    r.fault = k.fault || k2.fault;
    snprintf(line, sizeof line, "recheck sensor=%d (unpowered %d) -> %s", k2.on, k2.off, verdict(k2));
    b.log(line);
  }
  r.alarm = r.dry || r.fault;

  if (r.alarm) {
    b.log(r.fault ? "playing song: sensor fault (check or replace the sensor)" : "playing song");
    r.played = playSong(b, c, r.batteryMv);
  } else if (r.lowBattery) {
    b.log("low battery: playing warning");
    r.warned = playLowBatteryWarning(b, c);
  }
  r.sleepS = r.alarm ? c.drySleepS : c.wetSleepS;
  snprintf(line, sizeof line, "sleeping %lu s", (unsigned long)r.sleepS);
  b.log(line);
  return r;
}

bool shouldLog(uint32_t wake, int every, bool alarm, bool lastLoggedAlarm) {
  if (alarm || alarm != lastLoggedAlarm) return true;
  return every <= 1 || wake % (uint32_t)every == 0;
}
