#pragma once

namespace Config {
namespace Device {
static constexpr const char* kName = "Power Monitor";
static constexpr const char* kFirmwareVersion = "2.0";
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
static constexpr unsigned long kInitialRetryIntervalMs = 15000UL;
static constexpr unsigned long kResyncIntervalMs = 300000UL;
}  // namespace Time

namespace Weather {
static constexpr const char* kApiUrl = "YOUR_OPENWEATHERMAP_URL";
static constexpr unsigned long kRefreshIntervalMs = 600000UL;
static constexpr uint16_t kHttpTimeoutMs = 5000;
static constexpr int kMaxPayloadBytes = 4096;
}  // namespace Weather

namespace Sensors {
static constexpr unsigned long kDhtMinReadIntervalMs = 2500UL;
}  // namespace Sensors

namespace Web {
static constexpr uint16_t kPort = 80;
}  // namespace Web

namespace Watchdog {
static constexpr uint32_t kTimeoutMs = 8000;
}  // namespace Watchdog
}  // namespace Config
