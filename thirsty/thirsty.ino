// Thirsty Tree: a battery "dry water" alarm that plays O Christmas Tree.
// Builds for the Adafruit HUZZAH32 (ESP32) and the Feather M4 Express (SAMD51).
//
// Each wake: read the water sensor (powered only while reading).
//   wet -> sleep 30 min
//   dry -> recheck after 2 s; if still dry, play the song and sleep 10 min
// Then (ESP32, if thirsty/secrets.h exists) log the wake to a Google Sheet over Wi-Fi.
// Settings and pins: config.h. Behavior: src/core/. Board glue: src/board_*.cpp.

#include "config.h"
#include "src/board.h"

Board *board;

void setup() {
  board = &boardInit();
}

#ifdef CALIBRATE
// ./flash.sh <board> calibrate: print the sensor reading once a second.
void loop() {
  int off = readSensorUnpowered(*board);
  int raw = readSensor(*board, CONFIG);
  bool fault = off > CONFIG.faultOffRaw || raw > CONFIG.faultHighRaw;
  const char *verdict = fault ? "SENSOR FAULT" : raw < CONFIG.dryThreshold ? "dry" : "wet";
  char line[112];
#ifdef SENSOR_FLOATS
  static const char *const LEVEL[] = {"both floats down", "lower float up", "both floats up",
                                      "upper float up only"};
  snprintf(line, sizeof line, "floats %d = %s -> %s", raw,
           raw >= 0 && raw <= 3 ? LEVEL[raw] : "?", verdict);
#else
  snprintf(line, sizeof line, "raw %4d (0-4095)  unpowered %4d  threshold %d -> %s", raw, off,
           CONFIG.dryThreshold, verdict);
#endif
  board->log(line);
  board->delayMs(1000);
}
#elif defined(AUDIO_DIAG)
// ./flash.sh <board> diag: the same beeps at several sample rates, with underrun counts.
void loop() {
  board->log("audio diag starts in 3 s");
  board->delayMs(3000);
  audioDiagnostics(*board, CONFIG);
  for (;;) board->delayMs(1000);
}
#elif defined(VOLUME_SWEEP)
// ./flash.sh <board> volume: one sweep from the configured volume up to 1.0 in 0.1 steps, then
// silence. Press RESET to repeat.
void loop() {
  board->log("volume sweep starts in 3 s: N beeps = volume N/10");
  board->delayMs(3000);
  volumeSweep(*board, CONFIG, (int)(CONFIG.volume * 10 + 0.5f), 10);
  for (;;) board->delayMs(1000);
}
#else
void loop() {
  Result r = runOnce(*board, CONFIG);
  boardReport(r);         // after the song, so logging never delays the alarm
  boardSleep(r.sleepS);   // ESP32 reboots on wake; M4 continues here and loops
}
#endif
