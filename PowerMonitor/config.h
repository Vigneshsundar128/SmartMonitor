#pragma once

#include <stdint.h>

namespace Config {
namespace Device {
static constexpr const char* kName = "Power Monitor";
static constexpr const char* kFirmwareVersion = "3.0";
// mDNS host name: the dashboard is reachable at http://smartmonitor.local
static constexpr const char* kHostname = "smartmonitor";
}  // namespace Device

namespace Wifi {
static constexpr const char* kSsid = "YOUR_SSID";
static constexpr const char* kPassword = "YOUR_PASSWORD";
static constexpr unsigned long kRetryIntervalMs = 10000UL;
static constexpr uint8_t kRadioResetAfterFailures = 6;
}  // namespace Wifi

namespace Time {
static constexpr long kUtcOffsetSeconds = 19800;
static constexpr const char* kNtpServer = "pool.ntp.org";
// NTP only (no RTC). The core's SNTP client retries on its own until the first sync.
static constexpr unsigned long kResyncIntervalMs = 300000UL;
}  // namespace Time

namespace Weather {
// Either the current-weather or the forecast endpoint works, e.g.
// https://api.openweathermap.org/data/2.5/weather?q=Chennai,IN&units=metric&appid=KEY
// https://api.openweathermap.org/data/2.5/forecast?q=Chennai,IN&units=metric&cnt=1&appid=KEY
// Use units=metric: the dashboard shows degrees Celsius and km/h.
static constexpr const char* kApiUrl = "YOUR_OPENWEATHERMAP_URL";
static constexpr unsigned long kRefreshIntervalMs = 600000UL;
static constexpr uint16_t kHttpTimeoutMs = 5000;
}  // namespace Weather

namespace Billing {
// Electricity price per kWh, used for the cost figures on the dashboard.
// Set kTariffPerKwh to 0 to hide costs.
static constexpr float kTariffPerKwh = 6.5f;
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
