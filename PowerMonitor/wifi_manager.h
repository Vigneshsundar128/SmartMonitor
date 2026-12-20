#pragma once
// Wi-Fi manager.
//
// - No Wi-Fi saved (first boot or after a factory reset): opens the setup hotspot
//   "SmartMonitor-XXXX" with a captive portal. Phones open the setup page by themselves;
//   otherwise browse to http://192.168.4.1.
// - Wi-Fi saved: connects as a station and keeps reconnecting. If it cannot connect for
//   Config::Portal::kFallbackAfterMs (wrong password, new router), the setup hotspot opens as
//   well, so the settings can be fixed without a cable. It closes again once the device is
//   connected and nobody is using the hotspot.
#include <ESP8266WiFi.h>

void wifi_begin();
void wifi_update();  // network task: reconnects, runs the captive DNS, closes the fallback hotspot

bool wifi_is_connected();
IPAddress wifi_get_local_ip();
String wifi_get_mac();
int32_t wifi_get_rssi();  // dBm, 0 when disconnected

bool wifi_portal_active();
const char* wifi_ap_ssid();
IPAddress wifi_ap_ip();

// Network scan for the setup page. wifi_request_scan() only queues it (safe from web callbacks).
void wifi_request_scan();
// Writes {"scanning":true} or {"scanning":false,"networks":[{"ssid","rssi","secure"}...]}.
void wifi_scan_json(Print& out);
