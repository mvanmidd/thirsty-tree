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

// Google Sheet logging (ESP32 boards with thirsty/secrets.h): log every Nth wake, plus any wake
// that alarms or whose alarm state differs from the last logged one. 1 = every wake. Each logged
// wake costs ~0.15 mAh (Wi-Fi); an unlogged wake costs very little.
#define LOG_EVERY_N_WAKES 1

// ---------- per board ----------
// All boards use the same physical Feather header positions, so one FeatherWing (or one
// set of wires) works on any of them: TX = BCLK, 10/33 = LRC, 11/27 = DIN, 6/32 = SD,
// A1 = sensor + (S2: lower float), A2 = sensor S (S2: upper float). The M4's I2S pins are fixed; the others were chosen to match.
#if defined(ARDUINO_ADAFRUIT_FEATHER_ESP32S2)   // Adafruit ESP32-S2 Feather (product 5000)
#define BOARD_NAME "ESP32-S2 Feather"
// Two float switches (2026-12-20), ~1/2" apart, on the old resistive sensor's 3-pin connector
// (GND, A1, A2). Each closes to GND when its float rises. The board reads them with the internal
// pull-ups (on only while reading) and reports a level code in place of an ADC value, so the
// shared core's median, recheck and fault logic apply unchanged.
// Comment out SENSOR_FLOATS to go back to the resistive sensor (calibrated 2026-12-09 in tap
// water: dry 0, submerged 630-990; threshold 150).
#define SENSOR_FLOATS 1
#ifdef SENSOR_FLOATS
#define FLOAT_DRY 0                       // both open: alarm
#define FLOAT_LOW 1                       // lower closed, upper open: water between the floats
#define FLOAT_FULL 2                      // both closed
#define FLOAT_FAULT 3                     // upper closed, lower open: stuck float or broken wire
#define DRY_THRESHOLD 1                   // below FLOAT_LOW = dry
#define FAULT_HIGH_RAW 2                  // above FLOAT_FULL = fault
#define FAULT_OFF_RAW 0x7fffffff          // no unpowered check (pull-downs make both read closed)
// Never driven as outputs: a closed float would short the pin to GND.
// Found by test 2026-12-20: the lower float is wired to A1, the upper to A2.
#define PIN_FLOAT_LOW 17                  // A1    lower float
#define PIN_FLOAT_HIGH 16                 // A2    upper float  (the wing's 100k pull-down removed)
#else
#define DRY_THRESHOLD 150
#define PIN_SENSOR_PWR 17                 // A1    sensor +   (RTC pin: held low in deep sleep)
#define PIN_SENSOR_SIG 16                 // A2    sensor S   (ADC2: read before Wi-Fi starts)
#endif
#define PIN_AMP_SD 6                      // D6    amp SD     (RTC pin: held low in deep sleep)
#define PIN_I2S_BCLK 39                   // TX    amp BCLK
#define PIN_I2S_LRC 10                    // D10   amp LRC
#define PIN_I2S_DIN 11                    // D11   amp DIN
// No battery pin: the battery is read from the I2C fuel gauge (LC709203F or MAX17048).
#define BATTERY_FUEL_GAUGE 1
// USB disappears while the S2 sleeps. After a manual reset or power-on (not a timer wake), stay
// awake until this long after boot so ./flash.sh can find the board without the BOOT button.
#define FLASH_WINDOW_MS 60000

#elif defined(ARDUINO_ARCH_ESP32)        // Adafruit HUZZAH32 (ESP32-WROOM-32)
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
#error "Unsupported board: build with ./flash.sh <esp32|s2|m4>"
#endif

#ifndef FAULT_HIGH_RAW
#define FAULT_HIGH_RAW 2500               // above this = shorted sensor -> alarm (submerged reads ~500)
#endif
#ifndef FAULT_OFF_RAW
#define FAULT_OFF_RAW 200                 // unpowered reading above this = leakage -> alarm (healthy ~0)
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
    /* faultHighRaw */ FAULT_HIGH_RAW,
    /* faultOffRaw  */ FAULT_OFF_RAW,
    /* lowBattery % */ 15,       // at/below this, warn on every wake even when wet (~3.71 V)
};
