#include "watchdog.h"
#include <Arduino.h>
#include "config.h"

void watchdog_begin() {
#if defined(ESP8266)
  Serial.print("Last reset reason: ");
  Serial.println(ESP.getResetReason());
  ESP.wdtDisable();
  ESP.wdtEnable(Config::Watchdog::kTimeoutMs);
  ESP.wdtFeed();
  Serial.print("Watchdog enabled, timeout ms=");
  Serial.println(Config::Watchdog::kTimeoutMs);
#else
  Serial.println("Watchdog not enabled: unsupported board");
#endif
}

void watchdog_feed() {
#if defined(ESP8266)
  ESP.wdtFeed();
#endif
}
