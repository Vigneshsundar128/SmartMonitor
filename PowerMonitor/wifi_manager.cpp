#include "wifi_manager.h"
#include "config.h"
#include <string.h>
#include <ESP8266mDNS.h>

static unsigned long lastReconnectAttempt = 0;
static bool g_wasConnected = false;
static wl_status_t g_lastLoggedStatus = WL_IDLE_STATUS;
static uint8_t g_reconnectFailures = 0;
static bool g_mdnsStarted = false;

static bool wifi_credentials_configured() {
  return Config::Wifi::kSsid[0] != '\0' &&
         strcmp(Config::Wifi::kSsid, "YOUR_SSID") != 0;
}

void wifi_begin() {
  if (!wifi_credentials_configured()) {
    Serial.println("WiFi disabled: SSID not configured");
    return;
  }

  WiFi.mode(WIFI_STA);
  WiFi.persistent(false);
  WiFi.hostname(Config::Device::kHostname);
  WiFi.setSleepMode(WIFI_NONE_SLEEP);
  WiFi.setAutoReconnect(true);
  WiFi.begin(Config::Wifi::kSsid, Config::Wifi::kPassword);
  lastReconnectAttempt = millis();
  Serial.println("WiFi connection started");
}

void wifi_update() {
  if (!wifi_credentials_configured()) {
    return;
  }

  wl_status_t status = WiFi.status();
  if (status == WL_CONNECTED) {
    if (!g_wasConnected) {
      Serial.print("Connected. IP: ");
      Serial.println(WiFi.localIP());
      g_wasConnected = true;
      g_reconnectFailures = 0;
      if (!g_mdnsStarted && MDNS.begin(Config::Device::kHostname)) {
        MDNS.addService("http", "tcp", Config::Web::kPort);
        g_mdnsStarted = true;
        Serial.print("mDNS: http://");
        Serial.print(Config::Device::kHostname);
        Serial.println(".local");
      }
    }
    if (g_mdnsStarted) {
      MDNS.update();
    }
    return;
  }

  if (g_wasConnected || status != g_lastLoggedStatus) {
    Serial.print("WiFi unavailable, status=");
    Serial.println(status);
    g_wasConnected = false;
    g_lastLoggedStatus = status;
  }

  if (millis() - lastReconnectAttempt >= Config::Wifi::kRetryIntervalMs) {
    Serial.println("Retrying WiFi...");
    ++g_reconnectFailures;
    if (g_reconnectFailures >= Config::Wifi::kRadioResetAfterFailures) {
      Serial.println("Resetting WiFi radio");
      WiFi.mode(WIFI_OFF);
      delay(50);
      WiFi.mode(WIFI_STA);
      WiFi.setSleepMode(WIFI_NONE_SLEEP);
      WiFi.setAutoReconnect(true);
      g_reconnectFailures = 0;
    }
    WiFi.disconnect(false);
    WiFi.begin(Config::Wifi::kSsid, Config::Wifi::kPassword);
    lastReconnectAttempt = millis();
  }
}

bool wifi_is_connected() {
  return WiFi.status() == WL_CONNECTED;
}

IPAddress wifi_get_local_ip() {
  return WiFi.localIP();
}

String wifi_get_mac() {
  return WiFi.macAddress();
}

int32_t wifi_get_rssi() {
  return wifi_is_connected() ? WiFi.RSSI() : 0;
}
