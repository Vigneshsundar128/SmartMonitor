#include "weather.h"
#include <ESP8266HTTPClient.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include <string.h>
#include "wifi_manager.h"
#include "watchdog.h"
#include "config.h"

static WeatherData g_wx;

const WeatherData& weather_get() { return g_wx; }
float weather_get_temp() { return g_wx.temp; }
int weather_get_humidity() { return g_wx.humidity; }
const char* weather_get_desc() { return g_wx.desc; }
bool weather_has_data() { return g_wx.valid; }

void weather_begin() {
  memset(&g_wx, 0, sizeof(g_wx));
  g_wx.temp = NAN;
  g_wx.feelsLike = NAN;
  g_wx.windSpeed = NAN;
  snprintf(g_wx.desc, sizeof(g_wx.desc), "No weather data");
}

static void copy_str(char* out, size_t outSize, const char* in) {
  snprintf(out, outSize, "%s", in ? in : "");
}

// Accepts both the /weather (current) and /forecast (list[0]) response shapes.
static bool parse_weather(JsonDocument& doc) {
  bool isForecast = doc["list"].is<JsonArray>();
  JsonVariantConst root = doc.as<JsonVariantConst>();
  JsonVariantConst now = isForecast ? root["list"][0] : root;
  JsonVariantConst place = isForecast ? root["city"] : root;

  float temp = now["main"]["temp"] | NAN;
  int hum = now["main"]["humidity"] | -1;
  if (isnan(temp) || hum < 0 || hum > 100) {
    return false;
  }

  long tz = place["timezone"] | 0L;
  uint32_t rise = isForecast ? (place["sunrise"] | 0UL) : (root["sys"]["sunrise"] | 0UL);
  uint32_t set = isForecast ? (place["sunset"] | 0UL) : (root["sys"]["sunset"] | 0UL);

  g_wx.temp = temp;
  g_wx.feelsLike = now["main"]["feels_like"] | NAN;
  g_wx.humidity = hum;
  g_wx.windSpeed = now["wind"]["speed"] | NAN;
  copy_str(g_wx.desc, sizeof(g_wx.desc), now["weather"][0]["description"] | "Weather");
  copy_str(g_wx.condition, sizeof(g_wx.condition), now["weather"][0]["main"] | "");
  copy_str(g_wx.icon, sizeof(g_wx.icon), now["weather"][0]["icon"] | "");
  copy_str(g_wx.city, sizeof(g_wx.city), place["name"] | "");
  g_wx.sunrise = rise ? (uint32_t)(rise + tz) : 0;
  g_wx.sunset = set ? (uint32_t)(set + tz) : 0;
  g_wx.updatedMs = millis();
  g_wx.valid = true;
  return true;
}

void weather_update() {
  if (!wifi_is_connected()) {
    Serial.println("Skipping weather update: WiFi disconnected");
    return;
  }

  const char* url = Config::Weather::kApiUrl;
  if (url[0] == '\0' || strcmp(url, "YOUR_OPENWEATHERMAP_URL") == 0) {
    Serial.println("Skipping weather update: weather API URL not configured");
    return;
  }

  bool https = strncmp(url, "https://", 8) == 0;
  WiFiClientSecure secureClient;
  WiFiClient plainClient;
  if (https) {
    secureClient.setInsecure();
    secureClient.setBufferSizes(4096, 512);  // keeps TLS RAM use low on the ESP8266
    secureClient.setTimeout(Config::Weather::kHttpTimeoutMs);
  } else {
    plainClient.setTimeout(Config::Weather::kHttpTimeoutMs);
  }
  WiFiClient& client = https ? static_cast<WiFiClient&>(secureClient) : plainClient;

  HTTPClient http;
  http.useHTTP10(true);  // no chunked encoding, so the body can be parsed as a stream
  http.setTimeout(Config::Weather::kHttpTimeoutMs);
  if (!http.begin(client, url)) {
    Serial.println("Weather: failed to begin HTTP");
    return;
  }

  watchdog_feed();
  int code = http.GET();
  watchdog_feed();
  if (code != HTTP_CODE_OK) {
    Serial.print("Weather HTTP error: ");
    Serial.println(code > 0 ? String(code) : http.errorToString(code));
    http.end();
    return;
  }

  // Keep only the fields we use, so even a full 5-day forecast fits in RAM.
  JsonDocument filter;
  JsonObject f = filter.to<JsonObject>();
  for (JsonObject node : {f, f["list"].add<JsonObject>()}) {
    node["main"]["temp"] = true;
    node["main"]["feels_like"] = true;
    node["main"]["humidity"] = true;
    node["wind"]["speed"] = true;
    node["weather"][0]["description"] = true;
    node["weather"][0]["main"] = true;
    node["weather"][0]["icon"] = true;
  }
  f["name"] = true;
  f["timezone"] = true;
  f["sys"]["sunrise"] = true;
  f["sys"]["sunset"] = true;
  f["city"]["name"] = true;
  f["city"]["timezone"] = true;
  f["city"]["sunrise"] = true;
  f["city"]["sunset"] = true;

  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
  http.end();
  watchdog_feed();

  if (err) {
    Serial.print("Weather JSON error: ");
    Serial.println(err.c_str());
    return;
  }
  if (parse_weather(doc)) {
    Serial.println("Weather updated");
  } else {
    Serial.println("Weather data invalid");
  }
}
