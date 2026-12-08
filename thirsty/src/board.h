// Per-board glue. Exactly one of board_esp32.cpp / board_m4.cpp is compiled in.
#pragma once
#include "core/alarm.h"

Board &boardInit();                    // called once per boot
void boardSleep(uint32_t seconds);     // ESP32: never returns (wake = reboot). M4: returns on wake.
void boardReport(const Result &r);     // ESP32: best-effort row in the Google Sheet. M4: nothing.
