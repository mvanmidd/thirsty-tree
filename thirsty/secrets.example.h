// Copy this file to secrets.h in this folder (gitignored) and fill it in. Without secrets.h the
// alarm still builds and works; it just doesn't log to the Google Sheet. ESP32 only.
#pragma once

#define WIFI_SSID "your-network"
#define WIFI_PASSWORD "your-password"
// The Apps Script web app's /exec URL (Deploy > Manage deployments). Anyone with it can add rows.
#define SHEET_URL "https://script.google.com/macros/s/DEPLOYMENT_ID/exec"
