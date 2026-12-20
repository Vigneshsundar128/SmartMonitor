#include "ota_manager.h"
#include <ElegantOTA.h>
#include <ESPAsyncWebServer.h>
extern AsyncWebServer server;  // declared in webserver.cpp

void ota_setup() {
  // webserver.cpp creates the server and calls ElegantOTA.begin() in webserver_begin().
  Serial.println("OTA setup done (handled by webserver module).");
}

void ota_loop() {
  // Required: after an upload finishes, ElegantOTA only flags a reboot; this call performs it
  // (2 s later, so the browser gets the "success" response first). Without it the new firmware
  // is stored but never started until the next power cycle.
  ElegantOTA.loop();
}
