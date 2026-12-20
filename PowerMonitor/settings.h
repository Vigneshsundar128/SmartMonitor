#pragma once
// User settings, entered on the setup page and stored on flash (LittleFS, /settings.json).
// Nothing secret lives in the source code: a fresh device has no Wi-Fi settings and opens
// the setup hotspot (see wifi_manager.h).
#include <stddef.h>
#include <stdint.h>

struct Settings {
  char wifiSsid[33];     // empty = not configured
  char wifiPass[65];     // empty = open network
  char weatherCity[48];  // OpenWeatherMap "q", e.g. "Chennai,IN"; empty = weather off
  char weatherKey[48];   // OpenWeatherMap API key
  int32_t utcOffsetMin;  // local time offset from UTC in minutes, e.g. 330 for India
  float tariffPerKwh;    // electricity price per kWh, 0 hides costs
  char adminPass[33];    // empty = no login; else protects setup, settings API and OTA (user "admin")
};

// Mounts LittleFS and loads the settings (defaults if there are none). Call once in setup().
void settings_begin();

const Settings& settings();
bool settings_has_wifi();
long settings_utc_offset_seconds();
// Builds the OpenWeatherMap URL. False if city or key is missing.
bool settings_weather_url(char* out, size_t outSize);

// Safe to call from web callbacks: they only queue the work. settings_process() (run by the
// network task) writes the flash and then restarts the device so every module uses the new values.
void settings_request_save(const Settings& next);
void settings_request_factory_reset();
void settings_request_restart(uint32_t delayMs);
void settings_process();
