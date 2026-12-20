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
#include "setup_page.h"
#include "settings.h"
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
  json_num(*r, settings().tariffPerKwh, 2);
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

// ---------- Setup and settings ----------

static const char* const kAdminUser = "admin";

// True if the request may continue. With an admin password set, asks the browser to log in.
static bool require_admin(AsyncWebServerRequest* request) {
  const char* pass = settings().adminPass;
  if (pass[0] == '\0' || request->authenticate(kAdminUser, pass)) {
    return true;
  }
  request->requestAuthentication();
  return false;
}

static void send_json_error(AsyncWebServerRequest* request, int code, const char* message) {
  AsyncResponseStream* r = begin_json(request);
  r->setCode(code);
  r->print(F("{\"error\":"));
  json_str(*r, message);
  r->print('}');
  request->send(r);
}

static String form_value(AsyncWebServerRequest* request, const char* name) {
  const AsyncWebParameter* p = request->getParam(name, true);
  return p ? p->value() : String();
}

static void handle_setup_page(AsyncWebServerRequest* request) {
  if (!require_admin(request)) return;
  AsyncWebServerResponse* res =
      request->beginResponse(200, "text/html", (const uint8_t*)kSetupHtml, strlen_P(kSetupHtml));
  res->addHeader("Cache-Control", "no-store");
  request->send(res);
}

// Secrets are never sent back: only whether they are set.
static void handle_get_settings(AsyncWebServerRequest* request) {
  if (!require_admin(request)) return;
  const Settings& s = settings();
  AsyncResponseStream* r = begin_json(request);
  r->print(F("{\"ssid\":"));
  json_str(*r, s.wifiSsid);
  r->printf(",\"hasPass\":%s,\"city\":", s.wifiPass[0] ? "true" : "false");
  json_str(*r, s.weatherCity);
  r->printf(",\"hasWeatherKey\":%s,\"utcOffsetMin\":%ld,\"tariff\":", s.weatherKey[0] ? "true" : "false",
            (long)s.utcOffsetMin);
  json_num(*r, s.tariffPerKwh, 2);
  r->printf(",\"hasAdmin\":%s,\"connected\":%s,\"ip\":", s.adminPass[0] ? "true" : "false",
            wifi_is_connected() ? "true" : "false");
  json_str(*r, wifi_get_local_ip().toString().c_str());
  r->printf(",\"portal\":%s,\"apSsid\":", wifi_portal_active() ? "true" : "false");
  json_str(*r, wifi_ap_ssid());
  r->print(F(",\"host\":"));
  json_str(*r, Config::Device::kHostname);
  r->print('}');
  request->send(r);
}

static void handle_post_settings(AsyncWebServerRequest* request) {
  if (!require_admin(request)) return;
  const Settings& cur = settings();
  Settings next = cur;

  const String ssid = form_value(request, "ssid");
  const String pass = form_value(request, "pass");
  const String city = form_value(request, "city");
  const String wkey = form_value(request, "wkey");
  const String admin = form_value(request, "admin");
  const String utcMin = form_value(request, "utcMin");
  const String tariff = form_value(request, "tariff");

  if (ssid.length() < 1 || ssid.length() > 32) {
    return send_json_error(request, 400, "Wi-Fi name must be 1 to 32 characters");
  }
  // Empty password field: keep the saved one for the same network, else an open network.
  const bool sameNetwork = ssid == cur.wifiSsid;
  if (pass.length() > 0 && (pass.length() < 8 || pass.length() > 64)) {
    return send_json_error(request, 400, "Wi-Fi password must be 8 to 64 characters");
  }
  if (city.length() > sizeof(next.weatherCity) - 1 || wkey.length() > sizeof(next.weatherKey) - 1) {
    return send_json_error(request, 400, "Weather city or key too long");
  }
  if (admin.length() > sizeof(next.adminPass) - 1) {
    return send_json_error(request, 400, "Admin password too long");
  }
  const long offset = utcMin.toInt();
  if (utcMin.length() == 0 || offset < -720 || offset > 840) {
    return send_json_error(request, 400, "UTC offset must be between -12 and +14 hours");
  }
  const float price = tariff.toFloat();
  if (tariff.length() == 0 || !(price >= 0.0f && price <= 1000.0f)) {
    return send_json_error(request, 400, "Price per kWh must be between 0 and 1000");
  }

  snprintf(next.wifiSsid, sizeof(next.wifiSsid), "%s", ssid.c_str());
  if (pass.length() > 0 || !sameNetwork) {
    snprintf(next.wifiPass, sizeof(next.wifiPass), "%s", pass.c_str());
  }
  snprintf(next.weatherCity, sizeof(next.weatherCity), "%s", city.c_str());
  if (wkey.length() > 0) {
    snprintf(next.weatherKey, sizeof(next.weatherKey), "%s", wkey.c_str());
  }
  if (city.length() == 0) {
    next.weatherKey[0] = '\0';  // weather switched off
  }
  next.utcOffsetMin = (int32_t)offset;
  next.tariffPerKwh = price;
  if (admin == "-") {
    next.adminPass[0] = '\0';
  } else if (admin.length() > 0) {
    snprintf(next.adminPass, sizeof(next.adminPass), "%s", admin.c_str());
  }

  settings_request_save(next);  // the network task writes the flash and restarts the device
  AsyncResponseStream* r = begin_json(request);
  r->print(F("{\"ok\":true,\"restart\":true}"));
  request->send(r);
}

static void handle_factory_reset(AsyncWebServerRequest* request) {
  if (!require_admin(request)) return;
  settings_request_factory_reset();
  AsyncResponseStream* r = begin_json(request);
  r->print(F("{\"ok\":true,\"restart\":true}"));
  request->send(r);
}

static void handle_wifi_scan(AsyncWebServerRequest* request) {
  if (!require_admin(request)) return;
  if (request->hasParam("start") || WiFi.scanComplete() == WIFI_SCAN_FAILED) {
    wifi_request_scan();  // the network task starts it
    AsyncResponseStream* r = begin_json(request);
    r->print(F("{\"scanning\":true}"));
    request->send(r);
    return;
  }
  AsyncResponseStream* r = begin_json(request);
  wifi_scan_json(*r);
  request->send(r);
}

// Requests for other host names while the hotspot is open are phones checking for internet
// (captive portal detection): send them to the setup page so it pops up by itself.
static bool redirect_to_portal(AsyncWebServerRequest* request) {
  if (!wifi_portal_active()) return false;
  const String host = request->host();
  if (host == wifi_ap_ip().toString() || host == wifi_get_local_ip().toString()) return false;
  request->redirect(String("http://") + wifi_ap_ip().toString() + "/setup");
  return true;
}

void webserver_begin() {
  server.on("/", HTTP_GET, [](AsyncWebServerRequest* request) {
    if (redirect_to_portal(request)) return;
    if (!settings_has_wifi()) {
      request->redirect("/setup");
      return;
    }
    AsyncWebServerResponse* res =
        request->beginResponse(200, "text/html", kIndexHtmlGz, kIndexHtmlGzLen);
    res->addHeader("Content-Encoding", "gzip");
    res->addHeader("Cache-Control", "no-cache");
    request->send(res);
  });
  server.on("/api/status", HTTP_GET, handle_status);
  server.on("/api/history", HTTP_GET, handle_history);
  server.on("/data", HTTP_GET, handle_legacy_data);
  server.on("/setup", HTTP_GET, handle_setup_page);
  server.on("/api/settings", HTTP_GET, handle_get_settings);
  server.on("/api/settings", HTTP_POST, handle_post_settings);
  server.on("/api/factory-reset", HTTP_POST, handle_factory_reset);
  server.on("/api/wifi/scan", HTTP_GET, handle_wifi_scan);
  server.onNotFound([](AsyncWebServerRequest* request) {
    if (redirect_to_portal(request)) return;
    request->send(404, "application/json", "{\"error\":\"not found\"}");
  });

  ElegantOTA.begin(&server);  // firmware update page at /update
  if (settings().adminPass[0]) {
    ElegantOTA.setAuth(kAdminUser, settings().adminPass);
  }
  server.begin();
  Serial.println("HTTP server started");
}
