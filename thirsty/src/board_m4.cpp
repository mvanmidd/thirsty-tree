#if defined(ADAFRUIT_FEATHER_M4_EXPRESS)
#include <Adafruit_SleepyDog.h>
#include <Adafruit_ZeroI2S.h>
#include <Arduino.h>
#include "../config.h"
#include "board.h"

namespace {

class M4Board : public Board {
 public:
  void sensorPower(bool on) override { digitalWrite(PIN_SENSOR_PWR, on); }
  int adcRead() override { return analogRead(PIN_SENSOR_SIG); }
  int batteryMv() override { return analogRead(PIN_VBAT) * 2 * 3300L / 4095; }
  void delayMs(uint32_t ms) override { delay(ms); }
  void log(const char *line) override { Serial.println(line); }
  bool audioBegin(uint32_t rate) override {
    // 32-bit slots, 16-bit sample in the top half: the MAX98357A takes any of 16/24/32.
    if (!i2s_.begin(I2S_32_BIT, rate)) return false;
    i2s_.enableTx();
    return true;
  }
  void ampEnable(bool on) override { digitalWrite(PIN_AMP_SD, on); }
  void audioWrite(const int16_t *mono, size_t n) override {
    for (size_t i = 0; i < n; i++) {
      int32_t s = (int32_t)mono[i] << 16;
      i2s_.write(s, s);   // blocks until the FIFO has room: this sets the playback pace
    }
  }
  void audioEnd() override { i2s_.disableTx(); }

 private:
  Adafruit_ZeroI2S i2s_;
};

M4Board board;

}  // namespace

Board &boardInit() {
  Serial.begin(115200);
#if defined(TEST_MODE) || defined(CALIBRATE) || defined(VOLUME_SWEEP) || defined(AUDIO_DIAG)
  for (uint32_t t = millis(); !Serial && millis() - t < 3000;) {}   // give the monitor a moment
#endif
  analogReadResolution(12);
  pinMode(PIN_AMP_SD, OUTPUT);
  digitalWrite(PIN_AMP_SD, LOW);
  pinMode(PIN_SENSOR_PWR, OUTPUT);
  digitalWrite(PIN_SENSOR_PWR, LOW);
  Serial.println("\n[" BOARD_NAME "] boot");
  return board;
}

void boardReport(const Result &) {}   // no Wi-Fi on the M4

// Pin levels are kept in standby, so the amp (SD) and sensor power stay low while asleep.
void boardSleep(uint32_t seconds) {
  Serial.flush();
#ifdef TEST_MODE
  // Fake sleep: real standby turns USB off, and the serial monitor would lose the board.
  delay(seconds * 1000UL);
#else
  uint32_t ms = seconds * 1000UL;
  while (ms) {
    int slept = Watchdog.sleep(ms > 16000 ? 16000 : ms);   // WDT wakes at most every ~16 s
    if (slept <= 0) break;
    ms = (uint32_t)slept >= ms ? 0 : ms - slept;
  }
#endif
}

#endif
