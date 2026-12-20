#include "timekeeper.h"
#include <Arduino.h>
#include <time.h>
#include <coredecls.h>  // settimeofday_cb
#include <TimeLib.h>
#include "lcd_display.h"
#include "config.h"
#include "settings.h"

// Time comes from NTP only (no RTC module). The ESP8266 core's SNTP client runs inside the
// network stack: it never blocks the firmware, starts as soon as Wi-Fi has an IP address,
// retries on its own and resyncs every Config::Time::kResyncIntervalMs. Between syncs the
// chip's system clock keeps counting.
//
// Epochs returned by timekeeper_get_epoch() are LOCAL time (UTC + the offset from settings),
// because the daily tracker and the dashboard expect that. timekeeper_get_utc() gives UTC.

// Any clock before this is "never synced" (the system clock starts at 1970 after boot).
static const time_t kMinValidUtc = 1700000000;  // 2023-11-14

static volatile bool g_synced = false;
static volatile uint32_t g_syncCount = 0;
static volatile uint32_t g_lastSyncMs = 0;

// How often the core's SNTP client resyncs (the core default is 1 hour).
extern "C" uint32_t sntp_update_delay_MS_rfc_not_less_than_15000() {
  return Config::Time::kResyncIntervalMs;
}

static void on_time_set(bool fromSntp) {
  // Runs in the network stack's context: only record the event, no Serial / LCD work here.
  if (fromSntp) {
    g_synced = true;
    g_syncCount++;
    g_lastSyncMs = millis();
  }
}

void timekeeper_begin() {
  settimeofday_cb(on_time_set);
  // Offsets 0: the system clock stays in UTC and the local offset is applied explicitly below.
  configTime(0, 0, Config::Time::kNtpServer, "time.google.com", "time.cloudflare.com");
}

void timekeeper_update() {
  static uint32_t reported = 0;
  if (g_syncCount != reported) {
    reported = g_syncCount;
    Serial.printf("NTP synced (#%lu), UTC epoch %lu\n", (unsigned long)reported,
                  (unsigned long)time(nullptr));
  }
}

bool timekeeper_is_synced() {
  return g_synced && time(nullptr) >= kMinValidUtc;
}

unsigned long timekeeper_get_utc() {
  return timekeeper_is_synced() ? (unsigned long)time(nullptr) : 0;
}

unsigned long timekeeper_get_epoch() {
  const unsigned long utc = timekeeper_get_utc();
  return utc ? (unsigned long)((long)utc + settings_utc_offset_seconds()) : 0;
}

unsigned long timekeeper_seconds_since_sync() {
  return g_syncCount ? (millis() - g_lastSyncMs) / 1000UL : 0;
}

void timekeeper_display() {
  char buf[32];
  snprintf(buf, sizeof(buf), "Date and Time %c", 2);
  lcd_write_line(0, buf);

  const time_t epochTime = (time_t)timekeeper_get_epoch();
  if (epochTime == 0) {
    lcd_write_line(1, "Date: --/--/----");
    lcd_write_line(2, "Time: --:--:--");
    lcd_write_line(3, "Day: Not Synced");
    return;
  }

  static const char* const kDays[7] = {"Sunday", "Monday", "Tuesday", "Wednesday",
                                       "Thursday", "Friday", "Saturday"};
  const int hr = hour(epochTime);

  snprintf(buf, sizeof(buf), "Date:%02d/%02d/%04d", day(epochTime), month(epochTime), year(epochTime));
  lcd_write_line(1, buf);

  snprintf(buf, sizeof(buf), "Time:%02d:%02d:%02d %s", (hr % 12) == 0 ? 12 : (hr % 12),
           minute(epochTime), second(epochTime), hr < 12 ? "AM" : "PM");
  lcd_write_line(2, buf);

  snprintf(buf, sizeof(buf), "Day:%s", kDays[weekday(epochTime) - 1]);
  lcd_write_line(3, buf);
}
