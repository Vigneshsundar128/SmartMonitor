#include "settings.h"
#include <Arduino.h>
#include <LittleFS.h>
#include <ArduinoJson.h>
#include <string.h>
#include "config.h"

static const char* const kPath = "/settings.json";
static const char* const kTmpPath = "/settings.tmp";

static Settings g_settings;
static bool g_fsOk = false;

// Work queued by web callbacks, done by settings_process() in the network task.
static Settings g_pending;
static volatile bool g_saveRequested = false;
static volatile bool g_resetRequested = false;
static volatile uint32_t g_restartAtMs = 0;  // 0 = no restart planned

static void copy_str(char* out, size_t outSize, const char* in) {
  snprintf(out, outSize, "%s", in ? in : "");
}

static void set_defaults(Settings& s) {
  memset(&s, 0, sizeof(s));
  s.utcOffsetMin = (int32_t)(Config::Time::kUtcOffsetSeconds / 60);
  s.tariffPerKwh = Config::Billing::kTariffPerKwh;
}

static void sanitize(Settings& s) {
  if (s.utcOffsetMin < -720 || s.utcOffsetMin > 840) {
    s.utcOffsetMin = (int32_t)(Config::Time::kUtcOffsetSeconds / 60);
  }
  if (!(s.tariffPerKwh >= 0.0f && s.tariffPerKwh <= 1000.0f)) {  // also catches NaN
    s.tariffPerKwh = Config::Billing::kTariffPerKwh;
  }
}

static bool load_file(const char* path, Settings& out) {
  File f = LittleFS.open(path, "r");
  if (!f) {
    return false;
  }
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, f);
  f.close();
  if (err) {
    Serial.printf("Settings: %s is damaged (%s)\n", path, err.c_str());
    return false;
  }
  set_defaults(out);
  copy_str(out.wifiSsid, sizeof(out.wifiSsid), doc["ssid"] | "");
  copy_str(out.wifiPass, sizeof(out.wifiPass), doc["pass"] | "");
  copy_str(out.weatherCity, sizeof(out.weatherCity), doc["city"] | "");
  copy_str(out.weatherKey, sizeof(out.weatherKey), doc["wkey"] | "");
  out.utcOffsetMin = doc["utcMin"] | out.utcOffsetMin;
  out.tariffPerKwh = doc["tariff"] | out.tariffPerKwh;
  copy_str(out.adminPass, sizeof(out.adminPass), doc["admin"] | "");
  sanitize(out);
  return true;
}

// Writes a temp file and renames it over the old one, so a power cut never leaves a
// half-written settings file (at worst the old or the new file survives).
static bool save_file(const Settings& s) {
  if (!g_fsOk) {
    return false;
  }
  JsonDocument doc;
  doc["v"] = 1;
  doc["ssid"] = s.wifiSsid;
  doc["pass"] = s.wifiPass;
  doc["city"] = s.weatherCity;
  doc["wkey"] = s.weatherKey;
  doc["utcMin"] = s.utcOffsetMin;
  doc["tariff"] = s.tariffPerKwh;
  doc["admin"] = s.adminPass;

  File f = LittleFS.open(kTmpPath, "w");
  if (!f) {
    return false;
  }
  const size_t written = serializeJson(doc, f);
  f.close();
  if (written == 0) {
    return false;
  }
  if (!LittleFS.rename(kTmpPath, kPath)) {
    LittleFS.remove(kPath);
    if (!LittleFS.rename(kTmpPath, kPath)) {
      return false;
    }
  }
  return true;
}

void settings_begin() {
  set_defaults(g_settings);
  g_fsOk = LittleFS.begin();  // formats the partition on first use
  if (!g_fsOk) {
    Serial.println("Settings: LittleFS mount failed, using defaults");
    return;
  }
  if (load_file(kPath, g_settings)) {
    Serial.println("Settings loaded");
  } else if (load_file(kTmpPath, g_settings)) {
    // Power was lost between writing the temp file and renaming it.
    Serial.println("Settings recovered from temp file");
    save_file(g_settings);
  } else {
    Serial.println("Settings: none saved yet, setup needed");
  }
}

const Settings& settings() { return g_settings; }

bool settings_has_wifi() { return g_settings.wifiSsid[0] != '\0'; }

long settings_utc_offset_seconds() { return (long)g_settings.utcOffsetMin * 60L; }

bool settings_weather_url(char* out, size_t outSize) {
  if (g_settings.weatherCity[0] == '\0' || g_settings.weatherKey[0] == '\0') {
    return false;
  }
  // URL-encode the city ("New Delhi,IN" -> "New%20Delhi,IN").
  char city[3 * sizeof(g_settings.weatherCity)];
  size_t n = 0;
  for (const char* p = g_settings.weatherCity; *p && n + 4 < sizeof(city); ++p) {
    const unsigned char c = (unsigned char)*p;
    if (isalnum(c) || c == ',' || c == '-' || c == '.' || c == '_') {
      city[n++] = (char)c;
    } else {
      n += snprintf(city + n, sizeof(city) - n, "%%%02X", c);
    }
  }
  city[n] = '\0';
  const int len = snprintf(out, outSize,
                           "https://api.openweathermap.org/data/2.5/weather?q=%s&units=metric&appid=%s",
                           city, g_settings.weatherKey);
  return len > 0 && (size_t)len < outSize;
}

void settings_request_save(const Settings& next) {
  g_pending = next;
  sanitize(g_pending);
  g_saveRequested = true;
}

void settings_request_factory_reset() { g_resetRequested = true; }

void settings_request_restart(uint32_t delayMs) {
  g_restartAtMs = millis() + (delayMs ? delayMs : 1);
}

void settings_process() {
  if (g_saveRequested) {
    g_saveRequested = false;
    if (save_file(g_pending)) {
      g_settings = g_pending;
      Serial.println("Settings saved, restarting");
      settings_request_restart(1500);  // lets the browser receive the reply first
    } else {
      Serial.println("Settings: save failed");
    }
  }
  if (g_resetRequested) {
    g_resetRequested = false;
    if (g_fsOk) {
      LittleFS.remove(kPath);
      LittleFS.remove(kTmpPath);
    }
    set_defaults(g_settings);
    Serial.println("Factory reset: settings erased, restarting");
    settings_request_restart(1500);
  }
  if (g_restartAtMs != 0 && (int32_t)(millis() - g_restartAtMs) >= 0) {
    ESP.restart();
  }
}
