// Best-effort logging of each wake to a Google Sheet through an Apps Script web app (ESP32 only).
// One try, no retries: if Wi-Fi or the POST fails, the row is skipped. Needs
// ../secrets.h (WIFI_SSID, WIFI_PASSWORD, SHEET_URL); without it this does nothing.
#if defined(ARDUINO_ARCH_ESP32)
#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include "board.h"
#include "../config.h"

#if __has_include("../secrets.h")
#include "../secrets.h"
#endif

#if defined(WIFI_SSID) && defined(WIFI_PASSWORD) && defined(SHEET_URL)

namespace {
const uint32_t WIFI_TIMEOUT_MS = 10000;
const uint32_t HTTP_TIMEOUT_MS = 10000;

// Kept in RTC memory through deep sleep; reset on power-on and flashing.
RTC_DATA_ATTR uint32_t wakeCount = 0;
RTC_DATA_ATTR bool lastLoggedAlarm = false;

void off() {
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
}
}  // namespace

void boardReport(const Result &r) {
  uint32_t wake = wakeCount++;
  if (!shouldLog(wake, LOG_EVERY_N_WAKES, r.alarm, lastLoggedAlarm)) {
    Serial.printf("sheet: skipped (wake %lu, logging every %d)\n", (unsigned long)wake, LOG_EVERY_N_WAKES);
    return;
  }
  lastLoggedAlarm = r.alarm;   // best effort: counts as logged even if the POST fails
  uint32_t start = millis();
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    if (millis() - start > WIFI_TIMEOUT_MS) {
      Serial.println("sheet: no wifi, row skipped");
      off();
      return;
    }
    delay(50);
  }

  int water = r.secondRaw >= 0 ? r.secondRaw : r.firstRaw;   // the reading the decision used
  // No time: the board has no clock across deep sleep, so the Apps Script stamps each row.
  char body[160];
#ifdef SENSOR_FLOATS
  // One column per float: waterSensor = upper, waterSensor2 = lower; 1 = float up (water).
  int upper = water == FLOAT_FULL || water == FLOAT_FAULT;
  int lower = water == FLOAT_LOW || water == FLOAT_FULL;
  snprintf(body, sizeof body,
           "{\"batRaw\":%d,\"batPct\":%d,\"waterSensor\":%d,\"waterSensor2\":%d,\"alert\":%d,"
           "\"other\":\"\"}",
           r.batteryMv, batteryPercent(r.batteryMv), upper, lower, r.alarm ? 1 : 0);
#else
  snprintf(body, sizeof body,
           "{\"batRaw\":%d,\"batPct\":%d,\"waterSensor\":%d,\"alert\":%d,"
           "\"other\":\"\"}",
           r.batteryMv, batteryPercent(r.batteryMv), water, r.alarm ? 1 : 0);
#endif

  // Not secret data, so the certificate isn't checked: no CA bundle to keep current.
  NetworkClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.setTimeout(HTTP_TIMEOUT_MS);
  http.begin(client, SHEET_URL);
  http.addHeader("Content-Type", "application/json");
  int code = http.POST(body);
  // Apps Script runs doPost, then answers 302 to a page holding the output. Not following it
  // saves a second TLS connection; the row is already written.
  bool ok = code == 200 || code == 302;
  Serial.printf("sheet: %s %s (%lums) %s\n", ok ? "logged" : "failed",
                code < 0 ? http.errorToString(code).c_str() : String(code).c_str(),
                (unsigned long)(millis() - start), body);
  http.end();
  off();
}

#else
void boardReport(const Result &) {}   // no secrets.h: no logging
#endif
#endif
