#include "webserver.h"
#include "wifi_manager.h"
#include "pzem_driver.h"
#include <ESPAsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <ElegantOTA.h>
#include "webpage.h"
#include "config.h"

AsyncWebServer server(Config::Web::kPort); // single global server used by OTA and web UI

static void format_metric(char* out, size_t outSize, float value, uint8_t decimals) {
  if (isnan(value)) {
    snprintf(out, outSize, "Error");
  } else {
    snprintf(out, outSize, "%.*f", decimals, value);
  }
}

void webserver_begin() {
  server.on("/", HTTP_GET, [](AsyncWebServerRequest *request){
    request->send_P(200, "text/html", index_html, processor);
  });

  // data route serves JSON updated by pzem_driver
  server.on("/data", HTTP_GET, [](AsyncWebServerRequest *request){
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
  });

  ElegantOTA.begin(&server); // Start ElegantOTA
  server.begin();
  Serial.println("HTTP server started");
}
