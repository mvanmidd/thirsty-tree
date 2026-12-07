// Settings and pins. Edit this file to tune the alarm.
#pragma once
#include "src/core/alarm.h"

// ---------- behavior (both boards) ----------
#ifdef TEST_MODE                          // ./flash.sh <board> test
#define WET_SLEEP_S 30
#define DRY_SLEEP_S 20
#else
#define WET_SLEEP_S (30 * 60)
#define DRY_SLEEP_S (10 * 60)
#endif

// ---------- per board ----------
// Both boards use the same physical Feather header positions, so one FeatherWing (or one
// set of wires) works on either: TX = BCLK, 10/33 = LRC, 11/27 = DIN, 6/32 = SD, A1 = sensor +,
// A2 = sensor S. The M4's I2S pins are fixed; the ESP32's were chosen to match them.
#if defined(ARDUINO_ARCH_ESP32)          // Adafruit HUZZAH32 (ESP32-WROOM-32)
#define BOARD_NAME "HUZZAH32"
// Calibrated 2026-12-06 (raw 0-4095): dry ~0, barely touching water 176, submerged 450-550.
// 150: fully submerged in the actual tree-stand water reads only ~208 (vs 450-550 in a cup of tap
// water), so 250 and 330 both gave false alarms. Dry reads ~0.
#define DRY_THRESHOLD 150                 // below this = dry; recheck with ./flash.sh esp32 calibrate
#define PIN_SENSOR_PWR 25                 // A1    sensor +   (RTC pin: held low in deep sleep)
#define PIN_SENSOR_SIG 34                 // A2    sensor S   (ADC1, input-only)
#define PIN_AMP_SD 32                     // 32    amp SD     (RTC pin: held low in deep sleep)
#define PIN_I2S_BCLK 17                   // TX    amp BCLK   (same spot as the M4's TX)
#define PIN_I2S_LRC 33                    // 33    amp LRC    (same spot as the M4's D10)
#define PIN_I2S_DIN 27                    // 27    amp DIN    (same spot as the M4's D11)
#define PIN_VBAT 35                       // A13   battery / 2

#elif defined(ADAFRUIT_FEATHER_M4_EXPRESS)
#define BOARD_NAME "Feather M4"
// NOT CALIBRATED: starting from the ESP32's value. The M4's ADC reads somewhat differently,
// so run ./flash.sh m4 calibrate and adjust.
#define DRY_THRESHOLD 150
#define PIN_SENSOR_PWR A1                 // A1    sensor +   (used as a digital output)
#define PIN_SENSOR_SIG A2                 // A2    sensor S
#define PIN_AMP_SD 6                      // D6    amp SD
// I2S pins are fixed by the SAMD51 hardware: BCLK = TX (D1), LRC = D10, DIN = D11.
#define PIN_VBAT A6                       // battery / 2 (internal, VBATPIN)

#else
#error "Unsupported board: build for esp32:esp32:featheresp32 or adafruit:samd:adafruit_feather_m4"
#endif

static const Config CONFIG = {
    /* dryThreshold */ DRY_THRESHOLD,
    /* wetSleepS    */ WET_SLEEP_S,
    /* drySleepS    */ DRY_SLEEP_S,
    /* recheckMs    */ 2000,
    /* settleMs     */ 50,
    /* sampleRate   */ 22050,
    /* volume       */ 1.0f,     // all sweep steps sounded clean on the 15x20 mm speaker (2026-12-06)
    /* maxVolume    */ 1.0f,     // hard cap; set from ./flash.sh <board> volume
    /* bpm          */ 100,
    /* batteryBeeps */ true,     // after the song: 1-10 beeps = 10-100% battery
    /* faultHighRaw */ 2500,     // above this = shorted sensor -> alarm (submerged reads ~500)
    /* faultOffRaw  */ 200,      // unpowered reading above this = leakage -> alarm (healthy ~0)
    /* lowBattery % */ 15,       // at/below this, warn on every wake even when wet (~3.71 V)
};
