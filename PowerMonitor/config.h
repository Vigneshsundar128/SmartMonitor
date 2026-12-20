#pragma once

#include <stdint.h>

namespace Config {
namespace Device {
static constexpr const char* kName = "Power Monitor";
static constexpr const char* kFirmwareVersion = "3.1";
// mDNS host name: the dashboard is reachable at http://smartmonitor.local
static constexpr const char* kHostname = "smartmonitor";
}  // namespace Device

// Wi-Fi name and password, weather city and API key, UTC offset, tariff and admin password are
// NOT set here: enter them on the setup page (see wifi_manager.h). They are stored on the
// device's flash, never in the source code. Values below marked "default" are only used until
// the setup page saves something else.

namespace Wifi {
static constexpr unsigned long kRetryIntervalMs = 10000UL;
static constexpr uint8_t kRadioResetAfterFailures = 6;
}  // namespace Wifi

namespace Portal {
// Setup hotspot "SmartMonitor-XXXX" (last 4 hex digits of the MAC). WPA2 needs 8+ characters.
static constexpr const char* kApPassword = "smartsetup";
// Open the setup hotspot as well if the saved Wi-Fi cannot be reached for this long.
static constexpr unsigned long kFallbackAfterMs = 180000UL;
// Hold the screen button this long to erase the settings (energy history is kept).
static constexpr unsigned long kFactoryResetHoldMs = 10000UL;
}  // namespace Portal

namespace Time {
static constexpr long kUtcOffsetSeconds = 19800;  // default, India (UTC+5:30)
static constexpr const char* kNtpServer = "pool.ntp.org";
// NTP only (no RTC). The core's SNTP client retries on its own until the first sync.
static constexpr unsigned long kResyncIntervalMs = 300000UL;
}  // namespace Time

namespace Weather {
static constexpr unsigned long kRefreshIntervalMs = 600000UL;
static constexpr uint16_t kHttpTimeoutMs = 5000;
}  // namespace Weather

namespace Billing {
// Electricity price per kWh, used for the cost figures on the dashboard.
// A tariff of 0 hides costs.
static constexpr float kTariffPerKwh = 6.5f;  // default
static constexpr const char* kCurrency = "\u20b9";  // JSON escape for the rupee sign
// Load that fills the power gauge on the dashboard (watts).
static constexpr float kMaxLoadWatts = 5000.0f;
}  // namespace Billing

namespace Sensors {
static constexpr unsigned long kDhtMinReadIntervalMs = 2500UL;
}  // namespace Sensors

namespace Web {
static constexpr uint16_t kPort = 80;
// Lets other apps (Home Assistant, Node-RED, scripts on other origins) read the JSON API.
static constexpr bool kAllowCors = true;
}  // namespace Web

namespace Watchdog {
static constexpr uint32_t kTimeoutMs = 8000;
}  // namespace Watchdog
}  // namespace Config
