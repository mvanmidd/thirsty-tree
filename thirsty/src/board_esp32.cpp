#if defined(ARDUINO_ARCH_ESP32)
#include <Arduino.h>
#include <ESP_I2S.h>
#include <driver/gpio.h>
#include <esp_sleep.h>
#include "../config.h"
#include "board.h"
#ifdef BATTERY_FUEL_GAUGE
#include <Wire.h>
#include <Adafruit_MAX1704X.h>
#endif

namespace {

#ifdef BATTERY_FUEL_GAUGE
// The ESP32-S2 Feather reads the battery from an I2C fuel gauge: an LC709203F on older boards,
// a MAX17048 on boards made since mid-2023. Use whichever answers. The gauge is powered from the
// battery; the I2C pull-ups are on the switched PIN_I2C_POWER rail, which the core turns on at boot.
Adafruit_MAX17048 max17;

// LC709203F, minimal: Adafruit's library fails its setup writes on this board, and the voltage is
// all we need. Writes carry a CRC-8 (poly 0x07) over address, command and data. The chip may
// NACK the first transfer while it wakes, so writes are retried.
const uint8_t LC_ADDR = 0x0B;
uint8_t lcCrc(const uint8_t *d, int n) {
  uint8_t crc = 0;
  for (int i = 0; i < n; i++) {
    crc ^= d[i];
    for (int b = 0; b < 8; b++) crc = crc & 0x80 ? (crc << 1) ^ 0x07 : crc << 1;
  }
  return crc;
}
bool lcWrite(uint8_t cmd, uint16_t v) {
  uint8_t d[4] = {(uint8_t)(LC_ADDR << 1), cmd, (uint8_t)v, (uint8_t)(v >> 8)};
  for (int attempt = 0; attempt < 3; attempt++) {
    Wire.beginTransmission(LC_ADDR);
    Wire.write(cmd);
    Wire.write(d[2]);
    Wire.write(d[3]);
    Wire.write(lcCrc(d, 4));
    if (Wire.endTransmission() == 0) return true;
    delay(5);
  }
  return false;
}
int lcReadMv() {
  for (int attempt = 0; attempt < 3; attempt++) {
    Wire.beginTransmission(LC_ADDR);
    Wire.write(0x09);                                   // cell voltage, mV
    if (Wire.endTransmission(false) == 0 && Wire.requestFrom(LC_ADDR, (uint8_t)3) == 3) {
      uint8_t lo = Wire.read(), hi = Wire.read();
      Wire.read();                                      // CRC, not checked
      return lo | hi << 8;
    }
    delay(5);
  }
  return 0;
}
bool lcBegin() {
  Wire.beginTransmission(LC_ADDR);
  if (Wire.endTransmission() != 0 && (delay(5), Wire.beginTransmission(LC_ADDR), Wire.endTransmission() != 0))
    return false;
  bool ok = lcWrite(0x15, 0x0001);                      // power mode: operational (it may be asleep)
  if (!ok) Serial.println("fuel gauge: LC709203F power-mode write failed");
  return true;                                          // try reading the voltage anyway
}
enum { GAUGE_UNKNOWN, GAUGE_NONE, GAUGE_LC, GAUGE_MAX } gauge = GAUGE_UNKNOWN;

int fuelGaugeMv() {
  if (gauge == GAUGE_UNKNOWN) {
    delay(10);   // let the switched I2C pull-ups come up
    Wire.begin();
    gauge = GAUGE_NONE;
    for (int attempt = 0; attempt < 3 && gauge == GAUGE_NONE; attempt++) {   // first try can fail
      if (max17.begin(&Wire)) gauge = GAUGE_MAX;
      else if (lcBegin()) gauge = GAUGE_LC;
      else delay(50);
    }
    Serial.printf("fuel gauge: %s\n", gauge == GAUGE_MAX ? "MAX17048" : gauge == GAUGE_LC ? "LC709203F" : "none found");
    if (gauge == GAUGE_NONE) {
      Serial.print("I2C devices:");
      for (uint8_t a = 1; a < 127; a++) {
        Wire.beginTransmission(a);
        if (Wire.endTransmission() == 0) Serial.printf(" 0x%02X", a);
      }
      Serial.println();
    }
  }
  int mv = 0;
  if (gauge == GAUGE_MAX) {
    float v = max17.cellVoltage();
    mv = isnan(v) ? 0 : (int)(v * 1000 + 0.5f);
  } else if (gauge == GAUGE_LC) {
    mv = lcReadMv();
  }
  return mv;
}

// Turn the NeoPixel / STEMMA QT power off for sleep. The core turned it on at boot; the "on"
// level differs between board revisions, so read it back and drive the opposite.
void boardPowerOffForSleep() {
  bool on = digitalRead(PIN_I2C_POWER);
  gpio_hold_dis((gpio_num_t)PIN_I2C_POWER);
  digitalWrite(PIN_I2C_POWER, !on);
  gpio_hold_en((gpio_num_t)PIN_I2C_POWER);
  gpio_hold_dis((gpio_num_t)NEOPIXEL_POWER);   // early revisions: separate NeoPixel power pin
  pinMode(NEOPIXEL_POWER, OUTPUT);
  digitalWrite(NEOPIXEL_POWER, LOW);
  gpio_hold_en((gpio_num_t)NEOPIXEL_POWER);
}
#endif

volatile long underruns = 0;

// DMA finished a buffer that was never refilled: an underrun (auto_clear sends zeros).
bool IRAM_ATTR onSendQueueOverflow(i2s_chan_handle_t, i2s_event_data_t *, void *) {
  underruns = underruns + 1;
  return false;
}

// Drive a pin low and keep it low through deep sleep.
void holdLow(int pin) {
  gpio_hold_dis((gpio_num_t)pin);
  pinMode(pin, OUTPUT);
  digitalWrite(pin, LOW);
  gpio_hold_en((gpio_num_t)pin);
}

void drive(int pin, bool high) {
  gpio_hold_dis((gpio_num_t)pin);      // released from the deep-sleep hold
  pinMode(pin, OUTPUT);
  digitalWrite(pin, high);
}

#ifdef SENSOR_FLOATS
// Float switches close to GND. Pull-ups only while reading; pull-downs otherwise, so no current
// flows through a closed float and an open one isn't left floating. Never drive these pins.
void floatPins(int mode, bool hold) {
  for (int pin : {PIN_FLOAT_LOW, PIN_FLOAT_HIGH}) {
    gpio_hold_dis((gpio_num_t)pin);   // released from the deep-sleep hold
    pinMode(pin, mode);
    if (hold) gpio_hold_en((gpio_num_t)pin);
  }
}
#endif

class Esp32Board : public Board {
 public:
#ifdef SENSOR_FLOATS
  void sensorPower(bool on) override { floatPins(on ? INPUT_PULLUP : INPUT_PULLDOWN, false); }
  // A level code (FLOAT_* in config.h). A broken wire or dirty contact reads open, so it can only
  // look drier than it is: the alarm fails toward sounding.
  int adcRead() override {
    delay(5);   // the core takes the median of 9: ~45 ms, enough to ride out a bouncing contact
    bool low = digitalRead(PIN_FLOAT_LOW) == LOW, high = digitalRead(PIN_FLOAT_HIGH) == LOW;
    return high ? (low ? FLOAT_FULL : FLOAT_FAULT) : (low ? FLOAT_LOW : FLOAT_DRY);
  }
#else
  void sensorPower(bool on) override { drive(PIN_SENSOR_PWR, on); }
  int adcRead() override { return analogRead(PIN_SENSOR_SIG); }
#endif
#ifdef BATTERY_FUEL_GAUGE
  int batteryMv() override { return fuelGaugeMv(); }
#else
  int batteryMv() override { return analogReadMilliVolts(PIN_VBAT) * 2; }
#endif
  void delayMs(uint32_t ms) override { delay(ms); }
  void log(const char *line) override { Serial.println(line); }
  bool audioBegin(uint32_t rate) override {
    i2s_.setPins(PIN_I2S_BCLK, PIN_I2S_LRC, PIN_I2S_DIN);
    // Stereo with the sample duplicated: avoids the ESP32's mono-mode quirks.
    if (!i2s_.begin(I2S_MODE_STD, rate, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO)) return false;
    // Callbacks can only be registered while the channel is stopped.
    i2s_event_callbacks_t cbs = {};
    cbs.on_send_q_ovf = onSendQueueOverflow;
    i2s_channel_disable(i2s_.txChan());
    i2s_channel_register_event_callback(i2s_.txChan(), &cbs, nullptr);
    i2s_channel_enable(i2s_.txChan());
    underruns = 0;
    return true;
  }
  void audioResetStats() override { underruns = 0; }
  long audioUnderruns() override { return underruns; }
  void ampEnable(bool on) override { drive(PIN_AMP_SD, on); }
  void audioWrite(const int16_t *mono, size_t n) override {
    int16_t st[512];
    while (n) {
      size_t k = n < 256 ? n : 256;
      for (size_t i = 0; i < k; i++) st[2 * i] = st[2 * i + 1] = mono[i];
      i2s_.write((uint8_t *)st, k * 4);
      mono += k;
      n -= k;
    }
  }
  void audioEnd() override { i2s_.end(); }

 private:
  I2SClass i2s_;
};

Esp32Board board;

}  // namespace

Board &boardInit() {
  Serial.begin(115200);
#if defined(BATTERY_FUEL_GAUGE) && (defined(TEST_MODE) || defined(CALIBRATE) || defined(VOLUME_SWEEP) || defined(AUDIO_DIAG))
  // Native USB: the port reappears on each boot. Give the monitor a moment to reconnect.
  for (uint32_t t = millis(); !Serial && millis() - t < 3000;) delay(10);
#endif
#ifdef BATTERY_FUEL_GAUGE
  gpio_hold_dis((gpio_num_t)PIN_I2C_POWER);     // released from the sleep hold; the core set it on
  gpio_hold_dis((gpio_num_t)NEOPIXEL_POWER);
#endif
  analogReadResolution(12);
  drive(PIN_AMP_SD, false);
#ifdef SENSOR_FLOATS
  floatPins(INPUT_PULLDOWN, false);
#else
  analogSetPinAttenuation(PIN_SENSOR_SIG, ADC_11db);   // full 0-3.3 V range
  drive(PIN_SENSOR_PWR, false);
#endif
  Serial.printf("\n[%s] wake cause %d\n", BOARD_NAME, esp_sleep_get_wakeup_cause());
  return board;
}

void boardSleep(uint32_t seconds) {
#ifdef FLASH_WINDOW_MS
  if (esp_sleep_get_wakeup_cause() != ESP_SLEEP_WAKEUP_TIMER && millis() < FLASH_WINDOW_MS) {
    Serial.printf("reset/power-on: staying awake %lu s for flashing\n",
                  (unsigned long)((FLASH_WINDOW_MS - millis()) / 1000));
    while (millis() < FLASH_WINDOW_MS) delay(100);   // ./flash.sh's upload resets us from here
  }
#endif
  Serial.flush();
#ifdef SENSOR_FLOATS
  floatPins(INPUT_PULLDOWN, true);
#else
  holdLow(PIN_SENSOR_PWR);
#endif
  holdLow(PIN_AMP_SD);
#ifdef BATTERY_FUEL_GAUGE
  boardPowerOffForSleep();
#endif
  gpio_deep_sleep_hold_en();
  esp_sleep_enable_timer_wakeup((uint64_t)seconds * 1000000ULL);
  esp_deep_sleep_start();   // wakes by rebooting into setup()
}

#endif
