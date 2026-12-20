#pragma once
// NTP-only clock (no RTC module). See timekeeper.cpp.
void timekeeper_begin();
void timekeeper_update();   // scheduler task: logs sync events
void timekeeper_display();  // LCD date/time page
bool timekeeper_is_synced();
// Local epoch seconds (UTC + Config::Time::kUtcOffsetSeconds), or 0 until the first NTP sync.
unsigned long timekeeper_get_epoch();
// UTC epoch seconds, or 0 until the first NTP sync. Use this for messages to other devices.
unsigned long timekeeper_get_utc();
// Seconds since the last successful NTP sync (0 if never synced).
unsigned long timekeeper_seconds_since_sync();
