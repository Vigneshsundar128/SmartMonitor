#include "webserver.h"
#include "wifi_manager.h"
#include "pzem_driver.h"
#include "dht_sensor.h"
#include "weather.h"
#include "timekeeper.h"
#include "daily_tracker.h"
#include "scheduler.h"
#include <ESPAsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <ElegantOTA.h>
#include "webpage.h"
#include "config.h"

AsyncWebServer server(Config::Web::kPort);  // single global server used by OTA and web UI

// ---------- JSON helpers (streamed, no large buffers) ----------

static void json_num(Print& out, float value, uint8_t decimals) {
  if (isnan(value) || isinf(value)) {
    out.print(F("null"));
  } else {
    out.print(value, decimals);
  }
}

static void json_str(Print& out, const char* s) {
  out.print('"');
  for (; s && *s; ++s) {
    char c = *s;
    if (c == '"' || c == '\\') {
      out.print('\\');
      out.print(c);
    } else if ((uint8_t)c < 0x20) {
      out.printf("\\u%04x", (uint8_t)c);
    } else {
      out.print(c);
    }
  }
  out.print('"');
}

static void json_days(Print& out, const float* days) {
  out.print('[');
  for (int i = 0; i < kDailyTrackerDays; ++i) {
    if (i) out.print(',');
    json_num(out, days[i], 3);
  }
  out.print(']');
}

static AsyncResponseStream* begin_json(AsyncWebServerRequest* request) {
  AsyncResponseStream* res = request->beginResponseStream("application/json");
  res->addHeader("Cache-Control", "no-store");
  if (Config::Web::kAllowCors) {
    res->addHeader("Access-Control-Allow-Origin", "*");
  }
  return res;
}

// ---------- Routes ----------

static void handle_status(AsyncWebServerRequest* request) {
  AsyncResponseStream* r = begin_json(request);
  const bool meterOk = pzem_has_valid_data();
  const WeatherData& wx = weather_get();
  const float energy = pzem_get_energy();

  r->print(F("{\"device\":{\"name\":"));
  json_str(*r, Config::Device::kName);
  r->print(F(",\"fw\":"));
  json_str(*r, Config::Device::kFirmwareVersion);
  r->print(F(",\"host\":"));
  json_str(*r, Config::Device::kHostname);
  r->print(F(",\"ip\":"));
  json_str(*r, wifi_get_local_ip().toString().c_str());
  r->print(F(",\"mac\":"));
  json_str(*r, wifi_get_mac().c_str());
  r->print(F(",\"ssid\":"));
  json_str(*r, wifi_is_connected() ? WiFi.SSID().c_str() : "");
  r->printf(",\"rssi\":%ld,\"uptime\":%lu,\"heap\":%lu}",
            (long)wifi_get_rssi(), millis() / 1000UL, (unsigned long)ESP.getFreeHeap());

  r->printf(",\"time\":{\"synced\":%s,\"epoch\":%lu,\"sinceSync\":%lu}",
            timekeeper_is_synced() ? "true" : "false", timekeeper_get_epoch(),
            timekeeper_seconds_since_sync());

  r->printf(",\"power\":{\"online\":%s,\"voltage\":", meterOk ? "true" : "false");
  json_num(*r, pzem_get_voltage(), 1);
  r->print(F(",\"current\":"));
  json_num(*r, pzem_get_current(), 3);
  r->print(F(",\"power\":"));
  json_num(*r, pzem_get_power(), 1);
  r->print(F(",\"energy\":"));
  json_num(*r, energy, 3);
  r->print(F(",\"frequency\":"));
  json_num(*r, pzem_get_frequency(), 1);
  r->print(F(",\"pf\":"));
  json_num(*r, pzem_get_pf(), 2);

  r->print(F("},\"indoor\":{\"temp\":"));
  json_num(*r, dht_cached_temperature(), 1);
  r->print(F(",\"hum\":"));
  json_num(*r, dht_cached_humidity(), 0);

  r->printf("},\"weather\":{\"ok\":%s", wx.valid ? "true" : "false");
  if (wx.valid) {
    r->print(F(",\"temp\":"));
    json_num(*r, wx.temp, 1);
    r->print(F(",\"feels\":"));
    json_num(*r, wx.feelsLike, 1);
    r->printf(",\"hum\":%d,\"wind\":", wx.humidity);
    json_num(*r, wx.windSpeed, 1);
    r->print(F(",\"desc\":"));
    json_str(*r, wx.desc);
    r->print(F(",\"main\":"));
    json_str(*r, wx.condition);
    r->print(F(",\"icon\":"));
    json_str(*r, wx.icon);
    r->print(F(",\"city\":"));
    json_str(*r, wx.city);
    r->printf(",\"sunrise\":%lu,\"sunset\":%lu,\"age\":%lu",
              (unsigned long)wx.sunrise, (unsigned long)wx.sunset,
              (millis() - wx.updatedMs) / 1000UL);
  }

  r->print(F("},\"usage\":{\"today\":"));
  json_num(*r, daily_tracker_today_kwh(energy), 3);
  r->print(F(",\"tariff\":"));
  json_num(*r, Config::Billing::kTariffPerKwh, 2);
  r->print(F(",\"currency\":\""));
  r->print(Config::Billing::kCurrency);  // already JSON-escaped in config.h
  r->print(F("\",\"maxLoad\":"));
  json_num(*r, Config::Billing::kMaxLoadWatts, 0);
  r->print(F("}"));

  // Scheduler health: run time per task in microseconds and budget overruns.
  r->print(F(",\"tasks\":["));
  for (uint8_t i = 0; i < scheduler_task_count(); ++i) {
    const TaskInfo& t = scheduler_task(i);
    if (i) r->print(',');
    r->print(F("{\"name\":"));
    json_str(*r, t.name);
    r->printf(",\"runs\":%lu,\"lastUs\":%lu,\"maxUs\":%lu,\"budgetUs\":%lu,\"overruns\":%lu}",
              (unsigned long)t.runs, (unsigned long)t.lastUs, (unsigned long)t.maxUs,
              (unsigned long)t.budgetUs, (unsigned long)t.overruns);
  }
  r->print(F("]}"));
  request->send(r);
}

static void handle_history(AsyncWebServerRequest* request) {
  AsyncResponseStream* r = begin_json(request);
  r->printf("{\"cur\":{\"key\":%lu,\"days\":", (unsigned long)daily_tracker_current_month_key());
  json_days(*r, daily_tracker_current_days());
  r->printf("},\"prev\":{\"key\":%lu,\"days\":", (unsigned long)daily_tracker_previous_month_key());
  json_days(*r, daily_tracker_previous_days());
  r->print(F("}}"));
  request->send(r);
}

// Legacy endpoint kept for existing integrations (values are strings).
static void format_metric(char* out, size_t outSize, float value, uint8_t decimals) {
  if (isnan(value)) {
    snprintf(out, outSize, "Error");
  } else {
    snprintf(out, outSize, "%.*f", decimals, value);
  }
}

static void handle_legacy_data(AsyncWebServerRequest* request) {
  char voltage[12], current[12], power[12], energy[14], frequency[12], pf[12];
  char json[192];
  format_metric(voltage, sizeof(voltage), pzem_get_voltage(), 1);
  format_metric(current, sizeof(current), pzem_get_current(), 2);
  format_metric(power, sizeof(power), pzem_get_power(), 1);
  format_metric(energy, sizeof(energy), pzem_get_energy(), 3);
  format_metric(frequency, sizeof(frequency), pzem_get_frequency(), 1);
  format_metric(pf, sizeof(pf), pzem_get_pf(), 2);

  snprintf(json, sizeof(json),
           "{\"voltage\":\"%s\",\"current\":\"%s\",\"power\":\"%s\","
           "\"energy\":\"%s\",\"frequency\":\"%s\",\"pf\":\"%s\"}",
           voltage, current, power, energy, frequency, pf);
  request->send(200, "application/json", json);
}

void webserver_begin() {
  server.on("/", HTTP_GET, [](AsyncWebServerRequest* request) {
    AsyncWebServerResponse* res =
        request->beginResponse(200, "text/html", kIndexHtmlGz, kIndexHtmlGzLen);
    res->addHeader("Content-Encoding", "gzip");
    res->addHeader("Cache-Control", "no-cache");
    request->send(res);
  });
  server.on("/api/status", HTTP_GET, handle_status);
  server.on("/api/history", HTTP_GET, handle_history);
  server.on("/data", HTTP_GET, handle_legacy_data);
  server.onNotFound([](AsyncWebServerRequest* request) {
    request->send(404, "application/json", "{\"error\":\"not found\"}");
  });

  ElegantOTA.begin(&server);  // firmware update page at /update
  server.begin();
  Serial.println("HTTP server started");
}
