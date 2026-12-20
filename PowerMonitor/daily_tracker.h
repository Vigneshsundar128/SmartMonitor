#pragma once
#include <Arduino.h>

void daily_tracker_begin(float currentEnergy);
void daily_tracker_update(float currentEnergy);
void daily_tracker_display();

// Read-only views used by the web API.
static const int kDailyTrackerDays = 31;
// kWh used since local midnight (NAN until time and meter are available).
float daily_tracker_today_kwh(float currentEnergy);
uint32_t daily_tracker_current_month_key();   // yyyymm, 0 if unknown
uint32_t daily_tracker_previous_month_key();  // yyyymm, 0 if unknown
const float* daily_tracker_current_days();    // kDailyTrackerDays entries, index 0 = day 1
const float* daily_tracker_previous_days();
