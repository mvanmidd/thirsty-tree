// Host tests for the shared core (src/core): song data, synth, and the wake logic.
// Run with tests/run.sh. Also writes build/song.wav so the tune can be checked by ear.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include "core/alarm.h"
#include "core/song.h"
#include "core/synth.h"

static int failures = 0, checks = 0;
#define CHECK(cond, ...)                                                   \
  do {                                                                     \
    checks++;                                                              \
    if (!(cond)) {                                                         \
      failures++;                                                          \
      printf("  FAIL %s:%d: %s  ", __FILE__, __LINE__, #cond);             \
      printf(__VA_ARGS__);                                                 \
      printf("\n");                                                        \
    }                                                                      \
  } while (0)

static const Config CFG = {500, 1800, 600, 2000, 50, 22050, 0.3f, 1.0f, 100, true, 2500, 200, 15};

// ---------------- fake board ----------------
// Records every call as an event and enforces the power rules as it goes.
struct FakeBoard : Board {
  std::vector<int> readings;     // powered sensor values, one per readSensor() (all 9 samples)
  std::vector<int> offReadings = {0};   // unpowered values, one per readSensorUnpowered()
  size_t readIdx = 0, offIdx = 0;
  bool sensorOn = false, ampOn = false, audioOn = false, audioOk = true;
  std::vector<std::string> events;
  uint64_t sensorOnMs = 0, nowMs = 0, sensorOnSince = 0;
  size_t samplesWritten = 0, samplesWhileAmpOn = 0;
  int16_t peak = 0;
  int battery = 3900;
  std::vector<int16_t> audio;   // everything written while the amp was on
  int ampWithoutAudio = 0;

  void sensorPower(bool on) override {
    if (on && !sensorOn) sensorOnSince = nowMs;
    if (!on && sensorOn) sensorOnMs += nowMs - sensorOnSince;
    sensorOn = on;
    events.push_back(on ? "sensor+" : "sensor-");
  }
  int adcRead() override {
    if (!sensorOn) {   // unpowered read
      int v = offReadings[offIdx / 9 < offReadings.size() ? offIdx / 9 : offReadings.size() - 1];
      offIdx++;
      return v;
    }
    int v = readings[readIdx / 9 < readings.size() ? readIdx / 9 : readings.size() - 1];
    readIdx++;
    return v;
  }
  int batteryMv() override { return battery; }
  void delayMs(uint32_t ms) override { nowMs += ms; events.push_back("delay" + std::to_string(ms)); }
  std::vector<std::string> logs;
  void log(const char *l) override { logs.push_back(l); }
  std::vector<uint32_t> rates;
  bool audioBegin(uint32_t r) override { rates.push_back(r); events.push_back("audio+"); audioOn = audioOk; return audioOk; }
  void ampEnable(bool on) override {
    if (on && !audioOn) ampWithoutAudio++;
    ampOn = on;
    events.push_back(on ? "amp+" : "amp-");
  }
  void audioWrite(const int16_t *s, size_t n) override {
    samplesWritten += n;
    if (ampOn) { samplesWhileAmpOn += n; audio.insert(audio.end(), s, s + n); }
    for (size_t i = 0; i < n; i++) peak = abs(s[i]) > peak ? abs(s[i]) : peak;
  }
  void audioEnd() override { audioOn = false; events.push_back("audio-"); }
  int count(const char *e) const { int c = 0; for (auto &x : events) c += x == e; return c; }
  int index(const char *e) const { for (size_t i = 0; i < events.size(); i++) if (events[i] == e) return i; return -1; }
};

static void checkPowerOffAtEnd(const FakeBoard &b, const char *name) {
  CHECK(!b.sensorOn, "%s: sensor left powered", name);
  CHECK(!b.ampOn, "%s: amp left on", name);
  CHECK(!b.audioOn, "%s: audio left running", name);
  CHECK(b.readIdx % 9 == 0 && b.offIdx % 9 == 0, "%s: partial median (%zu / %zu reads)", name,
        b.readIdx, b.offIdx);
  CHECK(b.ampWithoutAudio == 0, "%s: amp enabled without audio running", name);
}

// ---------------- song ----------------
static void testSong() {
  printf("song\n");
  // Bar lines: the first note is a 1-beat pickup, so bars start at beats 1, 4, 7, ...
  float t = 0;
  for (size_t i = 0; i < SONG_LEN; i++) {
    float start = t, end = t + SONG[i].beats;
    float rel = start - 1;   // beats since the first downbeat
    if (i > 0) {
      float nextBar = ceilf(rel / 3 - 1e-4f) * 3;
      if (nextBar < rel + 1e-4f) nextBar += 3;
      CHECK(end - 1 <= nextBar + 1e-4f, "note %zu (beat %.2f, %.2f beats) crosses a bar line", i,
            start, SONG[i].beats);
    }
    t = end;
  }
  // Everything after the pickup is whole 3/4 bars.
  float afterPickup = t - SONG[0].beats;
  CHECK(fabsf(fmodf(afterPickup, 3)) < 1e-4f, "song length after pickup %.2f beats is not whole bars",
        afterPickup);
  float seconds = t * 60 / CFG.bpm;
  CHECK(seconds > 25 && seconds < 40, "song is %.1f s", seconds);

  // All notes in F major, in a range a small speaker handles.
  const int fMajor[] = {5, 7, 9, 10, 0, 2, 4};
  for (size_t i = 0; i < SONG_LEN; i++) {
    int m = SONG[i].midi;
    if (!m) continue;
    bool inKey = false;
    for (int pc : fMajor) inKey |= m % 12 == pc;
    CHECK(inKey, "note %zu (midi %d) not in F major", i, m);
    CHECK(m >= 60 + SONG_TRANSPOSE && m <= 74 + SONG_TRANSPOSE, "note %zu (midi %d) out of range", i, m);
  }
  // Opens the way the tune does: pickup C, then F F F G | A A A (transposed).
  CHECK(SONG_TRANSPOSE == 12, "song should be one octave up for the tiny speaker");
  // Lowest note at least ~500 Hz.
  for (size_t i = 0; i < SONG_LEN; i++)
    CHECK(!SONG[i].midi || 440 * pow(2, (SONG[i].midi - 69) / 12.0) > 500, "note %zu too low for the speaker", i);
  const int opening[] = {60, 65, 65, 65, 67, 69, 69, 69};
  for (int i = 0; i < 8; i++) CHECK(SONG[i].midi == opening[i] + SONG_TRANSPOSE, "opening note %d is %d", i, SONG[i].midi);
}

// ---------------- synth ----------------
static void writeWav(const char *path, const std::vector<int16_t> &a) {
  FILE *f = fopen(path, "wb");
  if (!f) return;
  uint32_t rate = CFG.sampleRate, bytes = a.size() * 2, v32;
  uint16_t v16;
  fwrite("RIFF", 1, 4, f); v32 = 36 + bytes; fwrite(&v32, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
  v32 = 16; fwrite(&v32, 4, 1, f); v16 = 1; fwrite(&v16, 2, 1, f); fwrite(&v16, 2, 1, f);
  fwrite(&rate, 4, 1, f); v32 = rate * 2; fwrite(&v32, 4, 1, f); v16 = 2; fwrite(&v16, 2, 1, f);
  v16 = 16; fwrite(&v16, 2, 1, f); fwrite("data", 1, 4, f); fwrite(&bytes, 4, 1, f);
  fwrite(a.data(), 2, a.size(), f);
  fclose(f);
}

static std::vector<int16_t> renderAll(size_t chunk) {
  SongPlayer p(SONG, SONG_LEN, CFG.bpm, CFG.sampleRate, CFG.volume);
  std::vector<int16_t> out;
  std::vector<int16_t> buf(chunk);
  size_t n;
  while ((n = p.render(buf.data(), chunk)) > 0) out.insert(out.end(), buf.begin(), buf.begin() + n);
  return out;
}

static void testSynth() {
  printf("synth\n");
  SongPlayer p(SONG, SONG_LEN, CFG.bpm, CFG.sampleRate, CFG.volume);
  std::vector<int16_t> a = renderAll(256);
  CHECK(a.size() == p.totalSamples(), "rendered %zu, expected %u", a.size(), p.totalSamples());
  // Chunk size must not change the output.
  std::vector<int16_t> b = renderAll(37), c = renderAll(1);
  CHECK(a == b && a == c, "output depends on chunk size");

  int peak = 0;
  for (int16_t s : a) peak = abs(s) > peak ? abs(s) : peak;
  CHECK(peak <= 32767 * CFG.volume + 1, "peak %d exceeds volume", peak);
  CHECK(peak > 32767 * CFG.volume * 0.5, "peak %d too quiet", peak);

  // Pitch: count rising zero crossings during the sustained part of each note.
  size_t start = 0;
  int pitchBad = 0;
  for (size_t i = 0; i < SONG_LEN; i++) {
    uint32_t n = SongPlayer::noteSamples(SONG[i], CFG.bpm, CFG.sampleRate);
    if (SONG[i].midi) {
      size_t from = start + n / 10, to = start + (size_t)(n * 0.8);
      int first = -1, last = -1, cycles = 0;
      for (size_t k = from + 1; k < to; k++)
        if (a[k - 1] < 0 && a[k] >= 0) { if (first < 0) first = k; else cycles++; last = k; }
      double hz = cycles ? (double)cycles * CFG.sampleRate / (last - first) : 0;
      double want = 440.0 * pow(2, (SONG[i].midi - 69) / 12.0);
      if (fabs(hz - want) / want > 0.002) {
        pitchBad++;
        printf("  note %zu: measured %.1f Hz, want %.1f\n", i, hz, want);
      }
      // No click at the note boundary: the release has reached (near) zero.
      int tail = 0;
      for (size_t k = start + n - 20; k < start + n; k++) tail = abs(a[k]) > tail ? abs(a[k]) : tail;
      CHECK(tail < peak / 20, "note %zu ends at amplitude %d (click)", i, tail);
    } else {
      bool silent = true;
      for (size_t k = start; k < start + n; k++) silent &= a[k] == 0;
      CHECK(silent, "rest %zu is not silent", i);
    }
    start += n;
  }
  CHECK(pitchBad == 0, "%d notes off pitch", pitchBad);

  writeWav("build/song.wav", a);
}

// ---------------- wake logic ----------------
static void testLogic() {
  printf("logic\n");
  {  // median ignores outliers
    struct Spiky : FakeBoard {
      int i = 0;
      int adcRead() override { FakeBoard::adcRead(); const int v[] = {900, 10, 905, 4095, 910, 0, 895, 4095, 902}; return v[i++ % 9]; }
    } b;
    b.readings = {0};
    int raw = readSensor(b, CFG);
    CHECK(raw == 902, "median %d", raw);
    CHECK(b.events.size() == 3 && b.events[0] == "sensor+" && b.events[1] == "delay50" &&
          b.events[2] == "sensor-", "readSensor sequence");
    checkPowerOffAtEnd(b, "median");
  }
  {  // wet: one reading, silent, long sleep
    FakeBoard b;
    b.readings = {2000};
    Result r = runOnce(b, CFG);
    CHECK(!r.dry && !r.played && r.sleepS == CFG.wetSleepS, "wet result");
    CHECK(r.secondRaw == -1, "wet should not recheck");
    CHECK(b.count("sensor+") == 1, "sensor powered %d times", b.count("sensor+"));
    CHECK(b.count("audio+") == 0 && b.count("amp+") == 0, "audio started while wet");
    CHECK(b.sensorOnMs <= 60, "sensor powered %llu ms", (unsigned long long)b.sensorOnMs);
    checkPowerOffAtEnd(b, "wet");
  }
  {  // dry twice: plays, short sleep
    FakeBoard b;
    b.readings = {100, 120};
    Result r = runOnce(b, CFG);
    CHECK(r.dry && r.played && r.sleepS == CFG.drySleepS, "dry result");
    CHECK(r.firstRaw == 100 && r.secondRaw == 120, "raws %d %d", r.firstRaw, r.secondRaw);
    CHECK(b.count("sensor+") == 2, "sensor powered %d times", b.count("sensor+"));
    CHECK(b.count("delay2000") == 1, "no recheck delay");
    // Sensor is off during the recheck wait and during playback.
    int d = b.index("delay2000"), a = b.index("audio+");
    CHECK(d > 0 && b.events[d - 1] == "sensor-", "sensor on during recheck wait");
    CHECK(a > 0 && b.events[a - 1] == "sensor-", "sensor on during playback");
    // Amp only on inside audio: audio+ < amp+ < amp- < audio-.
    int ap = b.index("amp+"), am = -1, ae = b.index("audio-");
    for (size_t i = ap; i < b.events.size(); i++) if (b.events[i] == "amp-") { am = i; break; }
    CHECK(a < ap && ap < am && am < ae, "amp/audio order");
    SongPlayer p(SONG, SONG_LEN, CFG.bpm, CFG.sampleRate, CFG.volume);
    CHECK(b.samplesWhileAmpOn > p.totalSamples(), "song not fully played with amp on");
    CHECK(b.samplesWritten > b.samplesWhileAmpOn, "no lead-in silence before amp on");
    CHECK(b.peak > 0, "silent playback");
    checkPowerOffAtEnd(b, "dry");
  }
  {  // a single dry glitch does not play
    FakeBoard b;
    b.readings = {100, 2000};
    Result r = runOnce(b, CFG);
    CHECK(!r.dry && !r.played && r.sleepS == CFG.wetSleepS, "glitch result");
    CHECK(b.count("audio+") == 0, "played on a glitch");
    checkPowerOffAtEnd(b, "glitch");
  }
  {  // threshold boundary: equal counts as wet
    FakeBoard b;
    b.readings = {CFG.dryThreshold};
    Result r = runOnce(b, CFG);
    CHECK(!r.dry && r.secondRaw == -1, "reading == threshold should be wet with no recheck");
    FakeBoard b2;
    b2.readings = {CFG.dryThreshold - 1};
    CHECK(runOnce(b2, CFG).dry, "reading just below threshold should be dry");
  }
  {  // audio failure: still sleeps the dry interval, amp never on
    FakeBoard b;
    b.readings = {100, 100};
    b.audioOk = false;
    Result r = runOnce(b, CFG);
    CHECK(r.dry && !r.played && r.sleepS == CFG.drySleepS, "audio-fail result");
    CHECK(b.count("amp+") == 0, "amp on after audio failure");
    checkPowerOffAtEnd(b, "audio fail");
  }
  {  // amp is forced off at the start of every wake
    FakeBoard b;
    b.readings = {2000};
    runOnce(b, CFG);
    CHECK(!b.events.empty() && b.events[0] == "amp-", "first event %s", b.events[0].c_str());
  }
}

// Counts bursts of sound separated by at least `gap` silent samples.
static int countBursts(const std::vector<int16_t> &a, size_t from, size_t gap) {
  int bursts = 0;
  size_t quiet = gap;
  for (size_t i = from; i < a.size(); i++) {
    if (a[i] != 0) { if (quiet >= gap) bursts++; quiet = 0; }
    else quiet++;
  }
  return bursts;
}

static void testBattery() {
  printf("battery beeps\n");
  CHECK(batteryPercent(4300) == 100 && batteryPercent(4200) == 100, "full");
  CHECK(batteryPercent(3300) == 0 && batteryPercent(2500) == 0, "empty");
  CHECK(batteryPercent(3840) == 50, "3.84 V = %d%%", batteryPercent(3840));
  int prev = -1;
  bool monotonic = true;
  for (int mv = 3000; mv <= 4400; mv += 5) { int p = batteryPercent(mv); monotonic &= p >= prev; prev = p; }
  CHECK(monotonic, "percent not monotonic in voltage");

  const int pct[] = {0, 1, 10, 11, 20, 55, 90, 91, 100};
  const int want[] = {1, 1, 1, 2, 2, 6, 9, 10, 10};
  for (int i = 0; i < 9; i++)
    CHECK(batteryBeepCount(pct[i]) == want[i], "%d%% -> %d beeps, want %d", pct[i], batteryBeepCount(pct[i]), want[i]);

  Note notes[MAX_BEEP_NOTES];
  for (int n = 1; n <= 10; n++) {
    size_t k = makeBeeps(n, notes);
    int tones = 0;
    for (size_t i = 0; i < k; i++) tones += notes[i].midi != 0;
    CHECK(k <= MAX_BEEP_NOTES && tones == n, "makeBeeps(%d): %d tones in %zu notes", n, tones, k);
    CHECK(notes[0].midi == 0, "no pause before beeps");
  }

  // End to end: count the beeps actually played after the song, through the amp.
  SongPlayer song(SONG, SONG_LEN, CFG.bpm, CFG.sampleRate, CFG.volume);
  size_t songEnd = CFG.sampleRate / 20 + song.totalSamples();   // amp-on lead-in + song
  const int mvs[] = {4200, 3840, 3700, 3400, 3000};
  const int beeps[] = {10, 5, 2, 1, 1};
  for (int i = 0; i < 5; i++) {
    FakeBoard b;
    b.readings = {100, 100};
    b.battery = mvs[i];
    Result r = runOnce(b, CFG);
    CHECK(r.played && r.batteryMv == mvs[i], "battery %d: not played", mvs[i]);
    int got = countBursts(b.audio, songEnd, CFG.sampleRate / 10);
    CHECK(got == beeps[i], "battery %d mV: heard %d beeps, want %d", mvs[i], got, beeps[i]);
    checkPowerOffAtEnd(b, "beeps");
    if (mvs[i] == 3840) writeWav("build/alarm.wav", b.audio);   // song + 5 beeps (50%)
  }
  {  // disabled: nothing after the song
    Config c = CFG;
    c.batteryBeeps = false;
    FakeBoard b;
    b.readings = {100, 100};
    runOnce(b, c);
    CHECK(countBursts(b.audio, songEnd, CFG.sampleRate / 10) == 0, "beeped while disabled");
  }
}

// Splits audio into bursts (runs separated by >= gap silent samples); returns each burst's peak.
static std::vector<int> burstPeaks(const std::vector<int16_t> &a, size_t gap) {
  std::vector<int> peaks;
  size_t quiet = gap;
  for (int16_t s : a) {
    if (s != 0) {
      if (quiet >= gap) peaks.push_back(0);
      peaks.back() = abs(s) > peaks.back() ? abs(s) : peaks.back();
      quiet = 0;
    } else quiet++;
  }
  return peaks;
}

static void testVolume() {
  printf("volume cap + sweep\n");
  Config c = CFG;
  c.volume = 0.8f; c.maxVolume = 0.4f;
  CHECK(effectiveVolume(c) == 0.4f, "cap not applied: %.2f", effectiveVolume(c));
  c.volume = 0.2f;
  CHECK(effectiveVolume(c) == 0.2f, "volume under cap changed");
  c.volume = 1.5f; c.maxVolume = 2.0f;
  CHECK(effectiveVolume(c) == 1.0f, "volume above 1 not clamped");
  c.volume = -1;
  CHECK(effectiveVolume(c) == 0, "negative volume");

  {  // playback obeys the cap
    Config capped = CFG;
    capped.volume = 1.0f; capped.maxVolume = 0.25f;
    FakeBoard b;
    b.readings = {100, 100};
    runOnce(b, capped);
    CHECK(b.peak <= 32767 * 0.25f + 1, "peak %d above cap", b.peak);
    CHECK(b.peak > 32767 * 0.25f * 0.8f, "peak %d well under cap", b.peak);
  }
  {  // the sweep: step N = N quiet beeps, then the line at N/10, getting louder each step
    FakeBoard b;
    volumeSweep(b, CFG, 3, 10);   // from 0.3 up
    checkPowerOffAtEnd(b, "sweep");
    CHECK(b.count("audio+") == 1 && b.count("amp+") == 1, "sweep should be one audio session");
    // A melody note's release reaches 0 for a few samples, so use a gap longer than that
    // but shorter than the 0.3 s between beeps.
    std::vector<int> peaks = burstPeaks(b.audio, CFG.sampleRate / 5);
    size_t want = 0;
    for (int s = 3; s <= 10; s++) want += s + 1;   // s beeps + 1 line
    CHECK(peaks.size() == want, "%zu bursts, want %zu", peaks.size(), want);
    if (peaks.size() == want) {
      size_t k = 0;
      int lastLine = 0;
      bool beepsQuiet = true, louder = true;
      for (int s = 3; s <= 10; s++) {
        for (int i = 0; i < s; i++) beepsQuiet &= peaks[k++] <= 32767 * SWEEP_BEEP_VOLUME + 1;
        int line = peaks[k++];
        float expect = 32767 * s / 10.0f;
        CHECK(line <= expect + 1 && line > expect * 0.8f, "step %d peak %d, want ~%.0f", s, line, expect);
        louder &= line > lastLine;
        lastLine = line;
      }
      CHECK(beepsQuiet, "announcement beeps too loud");
      CHECK(louder, "sweep not increasing");
    }
    CHECK(b.logs.size() == 9 && b.logs[0].find("step 3/10: volume 0.30") == 0 &&
          b.logs[7].find("step 10/10: volume 1.00") == 0, "sweep log lines");
    FakeBoard all;
    volumeSweep(all, CFG, 1, 10);
    CHECK(all.logs.size() == 11 && all.logs[0].find("step 1/10: volume 0.10") == 0, "full sweep from 0.1");
  }
}

static void testDiag() {
  printf("audio diag\n");
  FakeBoard b;
  audioDiagnostics(b, CFG);
  checkPowerOffAtEnd(b, "diag");
  CHECK(b.rates.size() == (size_t)DIAG_SETS, "%zu sessions", b.rates.size());
  for (int i = 0; i < DIAG_SETS && i < (int)b.rates.size(); i++)
    CHECK(b.rates[i] == DIAG_RATES[i], "session %d at %u Hz", i, b.rates[i]);
  CHECK(b.count("amp+") == DIAG_SETS && b.count("amp-") == DIAG_SETS, "amp on/off per set");
  CHECK(countBursts(b.audio, 0, CFG.sampleRate / 10) == 5 * DIAG_SETS, "%d beeps",
        countBursts(b.audio, 0, CFG.sampleRate / 10));
}

// Fail-safe: anything that can't be a healthy sensor sounds the alarm.
static void testFailSafe() {
  printf("fail-safe\n");
  struct Case { const char *name; std::vector<int> on, off; bool alarm, fault; };
  const Case cases[] = {
    {"healthy wet",                {900},        {0},        false, false},
    {"S shorted to + (always)",    {4095, 4095}, {0},        true,  true},
    {"short on first check only",  {4095, 900},  {0},        true,  true},
    {"short on recheck only",      {100, 4095},  {0},        true,  true},
    {"just under fault ceiling",   {2500},       {0},        false, false},
    {"just over fault ceiling",    {2501, 2501}, {0},        true,  true},
    {"leakage while unpowered",    {900, 900},   {800, 800}, true,  true},
    {"unpowered at limit",         {900},        {200},      false, false},
    {"unpowered just over limit",  {900, 900},   {201, 201}, true,  true},
    {"disconnected + pulldown",    {0, 0},       {0, 0},     true,  false},   // reads dry: alarm
    {"dry, then fault",            {100, 900},   {0, 900},   true,  true},
  };
  for (const Case &t : cases) {
    FakeBoard b;
    b.readings = t.on;
    b.offReadings = t.off;
    Result r = runOnce(b, CFG);
    CHECK(r.alarm == t.alarm && r.fault == t.fault, "%s: alarm=%d fault=%d", t.name, r.alarm, r.fault);
    CHECK(r.played == t.alarm, "%s: played=%d", t.name, r.played);
    CHECK(r.sleepS == (t.alarm ? CFG.drySleepS : CFG.wetSleepS), "%s: sleep %u", t.name, r.sleepS);
    // The unpowered read really is unpowered, and comes before the powered one.
    int off = b.index("sensor-"), on = b.index("sensor+");
    CHECK(off >= 0 && on > off, "%s: unpowered read not first", t.name);
    checkPowerOffAtEnd(b, t.name);
  }
  {  // the fault is named in the log
    FakeBoard b;
    b.readings = {4095, 4095};
    runOnce(b, CFG);
    bool named = false;
    for (auto &l : b.logs) named |= l.find("sensor fault") != std::string::npos;
    CHECK(named, "fault not logged");
  }
}

static void testLowBattery() {
  printf("low battery warning\n");
  {  // wet + low battery: warning plays, short and distinct, normal wet sleep
    FakeBoard b;
    b.readings = {900};
    b.battery = 3650;   // ~7%
    Result r = runOnce(b, CFG);
    CHECK(r.lowBattery && r.warned && !r.played && !r.alarm, "low+wet: warned=%d played=%d", r.warned, r.played);
    CHECK(r.sleepS == CFG.wetSleepS, "low+wet sleep %u", r.sleepS);
    SongPlayer warn(LOW_BATTERY_WARNING, LOW_BATTERY_WARNING_LEN, CFG.bpm, CFG.sampleRate, CFG.volume);
    SongPlayer song(SONG, SONG_LEN, CFG.bpm, CFG.sampleRate, CFG.volume);
    CHECK(b.samplesWhileAmpOn >= warn.totalSamples() && b.samplesWhileAmpOn < song.totalSamples() / 5,
          "warning length %zu", b.samplesWhileAmpOn);
    CHECK(b.peak > 0, "warning silent");
    checkPowerOffAtEnd(b, "low+wet");
  }
  {  // exactly at the threshold warns; just above doesn't
    FakeBoard at, above;
    at.readings = above.readings = {900};
    int mv = 3600;   // the highest voltage still at the threshold
    while (batteryPercent(mv + 1) <= CFG.lowBatteryPercent) mv++;
    at.battery = mv;
    above.battery = mv + 1;
    CHECK(runOnce(at, CFG).warned, "%d mV (%d%%) should warn", mv, batteryPercent(mv));
    CHECK(!runOnce(above, CFG).warned && above.count("audio+") == 0, "%d mV (%d%%) should not warn",
          mv + 1, batteryPercent(mv + 1));
  }
  {  // dry + low battery: the song plays (its 1-2 beeps say low), no separate warning
    FakeBoard b;
    b.readings = {100, 100};
    b.battery = 3650;
    Result r = runOnce(b, CFG);
    CHECK(r.played && !r.warned && b.count("audio+") == 1, "low+dry");
  }
  {  // warning notes are not the beep pitch, and fall
    bool falling = true;
    int last = 1000;
    for (size_t i = 0; i < LOW_BATTERY_WARNING_LEN; i++) {
      int m = LOW_BATTERY_WARNING[i].midi;
      if (!m) continue;
      falling &= m < last && m != 81;
      last = m;
    }
    CHECK(falling, "warning should be a falling figure distinct from the A5 beeps");
  }
}

static void testShouldLog() {
  // Every wake when every <= 1.
  for (uint32_t w = 0; w < 10; w++) CHECK(shouldLog(w, 1, false, false), "every=1 wake %u", w);
  CHECK(shouldLog(5, 0, false, false), "every=0 treated as every wake");
  // Every 4th quiet wake, starting with the first.
  int logged = 0;
  for (uint32_t w = 0; w < 12; w++) logged += shouldLog(w, 4, false, false);
  CHECK(logged == 3, "every=4: %d of 12 quiet wakes logged", logged);
  CHECK(shouldLog(0, 4, false, false), "first wake always logs");
  CHECK(!shouldLog(1, 4, false, false), "quiet off-cycle wake skipped");
  // Alarms always log; so does the first quiet wake after an alarm.
  CHECK(shouldLog(1, 4, true, false), "alarm logs off-cycle");
  CHECK(shouldLog(2, 4, true, true), "continuing alarm logs");
  CHECK(shouldLog(3, 4, false, true), "end of alarm logs off-cycle");
}

// The S2's float switches report level codes through adcRead (see config.h): 0 both open,
// 1 lower only, 2 both, 3 upper only. With its thresholds, the core must treat them as
// dry / wet / wet / fault. The unpowered read (pull-downs) always reads 2: not a fault.
static void testFloats() {
  printf("float switches\n");
  Config c = CFG;
  c.dryThreshold = 1;
  c.faultHighRaw = 2;
  c.faultOffRaw = 0x7fffffff;
  struct Case { const char *name; std::vector<int> on; bool alarm, fault; };
  const Case cases[] = {
    {"both floats down",         {0, 0}, true,  false},
    {"lower float up only",      {1},    false, false},
    {"both floats up",           {2},    false, false},
    {"upper float up only",      {3, 3}, true,  true},
    {"dry, then refilled",       {0, 2}, false, false},
    {"stuck float on recheck",   {0, 3}, true,  true},
  };
  for (const Case &t : cases) {
    FakeBoard b;
    b.readings = t.on;
    b.offReadings = {2};
    Result r = runOnce(b, c);
    CHECK(r.alarm == t.alarm && r.fault == t.fault, "%s: alarm=%d fault=%d", t.name, r.alarm, r.fault);
    CHECK(r.played == t.alarm, "%s: played=%d", t.name, r.played);
  }
}

int main() {
  testSong();
  testSynth();
  testLogic();
  testBattery();
  testVolume();
  testDiag();
  testFailSafe();
  testFloats();
  testLowBattery();
  testShouldLog();
  printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
