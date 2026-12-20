#include "wifi_manager.h"
#include <DNSServer.h>
#include <ESP8266mDNS.h>
#include <string.h>
#include "config.h"
#include "settings.h"

static DNSServer g_dns;
static bool g_portal = false;
static char g_apSsid[24] = "SmartMonitor";
static const IPAddress kApIp(192, 168, 4, 1);

static unsigned long g_lastReconnectAttempt = 0;
static unsigned long g_disconnectedSinceMs = 0;  // 0 = connected (or not trying)
static bool g_wasConnected = false;
static wl_status_t g_lastLoggedStatus = WL_IDLE_STATUS;
static uint8_t g_reconnectFailures = 0;
static bool g_mdnsStarted = false;

static volatile bool g_scanRequested = false;

static void sta_connect() {
  const Settings& s = settings();
  WiFi.begin(s.wifiSsid, s.wifiPass);
  g_lastReconnectAttempt = millis();
}

static void portal_start(bool keepStation) {
  // AP+STA even on first run: scanning for networks needs the station interface.
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAPConfig(kApIp, kApIp, IPAddress(255, 255, 255, 0));
  WiFi.softAP(g_apSsid, Config::Portal::kApPassword);
  g_dns.setErrorReplyCode(DNSReplyCode::NoError);
  g_dns.start(53, "*", kApIp);  // every name resolves to us: that is the captive portal
  g_portal = true;
  Serial.printf("Setup hotspot open: %s (password %s), http://%s/setup%s\n", g_apSsid,
                Config::Portal::kApPassword, kApIp.toString().c_str(),
                keepStation ? " (still trying the saved Wi-Fi)" : "");
}

static void portal_stop() {
  g_dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  g_portal = false;
  Serial.println("Setup hotspot closed");
}

void wifi_begin() {
  uint8_t mac[6];
  WiFi.macAddress(mac);
  snprintf(g_apSsid, sizeof(g_apSsid), "SmartMonitor-%02X%02X", mac[4], mac[5]);

  WiFi.persistent(false);  // settings live in settings.json, not in the SDK's flash area
  WiFi.setAutoConnect(false);
  WiFi.hostname(Config::Device::kHostname);
  WiFi.setSleepMode(WIFI_NONE_SLEEP);

  if (!settings_has_wifi()) {
    Serial.println("No Wi-Fi saved: starting setup hotspot");
    portal_start(false);
    return;
  }

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  sta_connect();
  g_disconnectedSinceMs = millis();
  Serial.printf("Connecting to Wi-Fi \"%s\"\n", settings().wifiSsid);
}

static void handle_scan_request() {
  if (!g_scanRequested) {
    return;
  }
  g_scanRequested = false;
  if (WiFi.scanComplete() == WIFI_SCAN_RUNNING) {
    return;
  }
  WiFi.scanDelete();
  WiFi.scanNetworks(true /* async */, false /* hidden */);
}

static void on_connected() {
  Serial.printf("Wi-Fi connected: IP %s, channel %d, RSSI %d dBm\n", WiFi.localIP().toString().c_str(),
                WiFi.channel(), WiFi.RSSI());
  g_wasConnected = true;
  g_reconnectFailures = 0;
  g_disconnectedSinceMs = 0;
  if (!g_mdnsStarted && MDNS.begin(Config::Device::kHostname)) {
    MDNS.addService("http", "tcp", Config::Web::kPort);
    g_mdnsStarted = true;
    Serial.printf("mDNS: http://%s.local\n", Config::Device::kHostname);
  }
}

void wifi_update() {
  if (g_portal) {
    g_dns.processNextRequest();
  }
  handle_scan_request();

  if (!settings_has_wifi()) {
    return;  // first-run setup: only the hotspot runs
  }

  const wl_status_t status = WiFi.status();
  if (status == WL_CONNECTED) {
    if (!g_wasConnected) {
      on_connected();
    }
    if (g_mdnsStarted) {
      MDNS.update();
    }
    // Fallback hotspot: close it once we are back online and nobody is on it.
    if (g_portal && WiFi.softAPgetStationNum() == 0) {
      portal_stop();
    }
    return;
  }

  if (g_wasConnected || status != g_lastLoggedStatus) {
    Serial.printf("Wi-Fi unavailable, status=%d\n", (int)status);
    g_wasConnected = false;
    g_lastLoggedStatus = status;
  }
  if (g_disconnectedSinceMs == 0) {
    g_disconnectedSinceMs = millis();
  }

  if (!g_portal && millis() - g_disconnectedSinceMs >= Config::Portal::kFallbackAfterMs) {
    Serial.println("Cannot reach the saved Wi-Fi: opening the setup hotspot too");
    portal_start(true);
  }

  // While someone uses the hotspot, pause reconnect attempts: each attempt makes the radio
  // hop channels, which drops the phone that is filling in the setup page.
  if (g_portal && WiFi.softAPgetStationNum() > 0) {
    return;
  }

  if (millis() - g_lastReconnectAttempt >= Config::Wifi::kRetryIntervalMs) {
    ++g_reconnectFailures;
    // A full radio reset would also kill the hotspot, so only do it while the hotspot is off.
    if (!g_portal && g_reconnectFailures >= Config::Wifi::kRadioResetAfterFailures) {
      Serial.println("Resetting Wi-Fi radio");
      WiFi.mode(WIFI_OFF);
      WiFi.mode(WIFI_STA);
      WiFi.setSleepMode(WIFI_NONE_SLEEP);
      WiFi.setAutoReconnect(true);
      g_reconnectFailures = 0;
    }
    Serial.println("Retrying Wi-Fi...");
    WiFi.disconnect(false);
    sta_connect();
  }
}

bool wifi_is_connected() { return WiFi.status() == WL_CONNECTED; }

IPAddress wifi_get_local_ip() { return WiFi.localIP(); }

String wifi_get_mac() { return WiFi.macAddress(); }

int32_t wifi_get_rssi() { return wifi_is_connected() ? WiFi.RSSI() : 0; }

bool wifi_portal_active() { return g_portal; }

const char* wifi_ap_ssid() { return g_apSsid; }

IPAddress wifi_ap_ip() { return kApIp; }

void wifi_request_scan() { g_scanRequested = true; }

static void json_escaped(Print& out, const char* s) {
  out.print('"');
  for (; *s; ++s) {
    const char c = *s;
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

void wifi_scan_json(Print& out) {
  const int n = WiFi.scanComplete();
  if (n < 0) {  // running, or never started
    out.print(F("{\"scanning\":true}"));
    return;
  }
  // Strongest first, one entry per SSID, at most 20.
  static const int kMax = 20;
  int order[kMax];
  int count = 0;
  for (int i = 0; i < n; ++i) {
    if (WiFi.SSID(i).length() == 0) continue;  // hidden network
    bool dup = false;
    for (int k = 0; k < count; ++k) {
      if (WiFi.SSID(order[k]) == WiFi.SSID(i)) {
        if (WiFi.RSSI(i) > WiFi.RSSI(order[k])) order[k] = i;
        dup = true;
        break;
      }
    }
    if (!dup && count < kMax) order[count++] = i;
  }
  for (int a = 1; a < count; ++a) {  // insertion sort by RSSI, descending
    const int v = order[a];
    int b = a - 1;
    while (b >= 0 && WiFi.RSSI(order[b]) < WiFi.RSSI(v)) {
      order[b + 1] = order[b];
      --b;
    }
    order[b + 1] = v;
  }
  out.print(F("{\"scanning\":false,\"networks\":["));
  for (int k = 0; k < count; ++k) {
    const int i = order[k];
    if (k) out.print(',');
    out.print(F("{\"ssid\":"));
    json_escaped(out, WiFi.SSID(i).c_str());
    out.printf(",\"rssi\":%d,\"secure\":%s}", (int)WiFi.RSSI(i),
               WiFi.encryptionType(i) == ENC_TYPE_NONE ? "false" : "true");
  }
  out.print(F("]}"));
}
