#if defined(ARDUINO_ARCH_ESP32)
#include <Arduino.h>
#include <ESP_I2S.h>
#include <driver/gpio.h>
#include <esp_sleep.h>
#include "../config.h"
#include "board.h"

namespace {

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

class Esp32Board : public Board {
 public:
  void sensorPower(bool on) override { drive(PIN_SENSOR_PWR, on); }
  int adcRead() override { return analogRead(PIN_SENSOR_SIG); }
  int batteryMv() override { return analogReadMilliVolts(PIN_VBAT) * 2; }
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
  analogReadResolution(12);
  analogSetPinAttenuation(PIN_SENSOR_SIG, ADC_11db);   // full 0-3.3 V range
  drive(PIN_AMP_SD, false);
  drive(PIN_SENSOR_PWR, false);
  Serial.printf("\n[%s] wake cause %d\n", BOARD_NAME, esp_sleep_get_wakeup_cause());
  return board;
}

void boardSleep(uint32_t seconds) {
  Serial.flush();
  holdLow(PIN_SENSOR_PWR);
  holdLow(PIN_AMP_SD);
  gpio_deep_sleep_hold_en();
  esp_sleep_enable_timer_wakeup((uint64_t)seconds * 1000000ULL);
  esp_deep_sleep_start();   // wakes by rebooting into setup()
}

#endif
