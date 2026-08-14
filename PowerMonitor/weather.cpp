#include "weather.h"
#include <ESP8266HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include <string.h>
#include "wifi_manager.h"
#include "config.h"

static float g_temp = NAN;
static int g_hum = 0;
static char g_desc[32] = "No weather data";
static bool g_hasWeatherData = false;

float weather_get_temp() { return g_temp; }
int weather_get_humidity() { return g_hum; }
const char* weather_get_desc() { return g_desc; }
bool weather_has_data() { return g_hasWeatherData; }

void weather_begin() {
  g_temp = NAN;
  g_hum = 0;
  snprintf(g_desc, sizeof(g_desc), "No weather data");
  g_hasWeatherData = false;
}

void weather_update() {
  if (!wifi_is_connected()) {
    Serial.println("Skipping weather update: WiFi disconnected");
    return;
  }

  if (Config::Weather::kApiUrl[0] == '\0' ||
      strcmp(Config::Weather::kApiUrl, "YOUR_OPENWEATHERMAP_URL") == 0) {
    Serial.println("Skipping weather update: weather API URL not configured");
    return;
  }

  WiFiClientSecure client;
  client.setInsecure();
  client.setTimeout(Config::Weather::kHttpTimeoutMs);
  HTTPClient http;
  if (!http.begin(client, Config::Weather::kApiUrl)) {
    Serial.println("Failed to begin HTTP");
    return;
  }
  http.setTimeout(Config::Weather::kHttpTimeoutMs);
  int code = http.GET();
  if (code > 0) {
    int payloadSize = http.getSize();
    if (payloadSize > Config::Weather::kMaxPayloadBytes) {
      Serial.println("Weather payload too large");
      http.end();
      return;
    }

    String payload = http.getString();
    StaticJsonDocument<2048> doc;
    auto err = deserializeJson(doc, payload);
    if (!err) {
      JsonObject forecast = doc["list"][0];
      float nextTemp = forecast["main"]["temp"] | NAN;
      int nextHum = forecast["main"]["humidity"] | -1;
      const char* nextDesc = forecast["weather"][0]["description"] | "Weather";
      if (!isnan(nextTemp) && nextHum >= 0 && nextHum <= 100) {
        g_temp = nextTemp;
        g_hum = nextHum;
        snprintf(g_desc, sizeof(g_desc), "%s", nextDesc);
        g_hasWeatherData = true;
        Serial.println("Weather updated");
      } else {
        Serial.println("Weather data invalid");
      }
    } else {
      Serial.print("JSON error: ");
      Serial.println(err.c_str());
    }
  } else {
    Serial.print("HTTP error: ");
    Serial.println(http.errorToString(code));
  }
  http.end();
}
