#include "daily_tracker.h"
#include <EEPROM.h>
#include <TimeLib.h>
#include "timekeeper.h"
#include "lcd_display.h"

// Stores finalized daily kWh for the current calendar month and the previous
// calendar month. A new month moves current-month data into previous-month data.
static const uint32_t kMagic = 0xD4172026;
static const int kDaysPerMonth = kDailyTrackerDays;
static const int kEepromSize = 320;
static const int kAddrMagic = 0;
static const int kAddrLastDayNumber = 4;
static const int kAddrLastEnergy = 8;
static const int kAddrCurrentMonth = 12;
static const int kAddrPreviousMonth = 16;
static const int kAddrCurrentDays = 20;
static const int kAddrPreviousDays = kAddrCurrentDays + (kDaysPerMonth * sizeof(float));

static float g_currentDays[kDaysPerMonth];
static float g_previousDays[kDaysPerMonth];
static unsigned long g_lastDayNumber = 0;
static float g_lastEnergyTotal = 0.0f;
static uint32_t g_currentMonthKey = 0;   // yyyymm
static uint32_t g_previousMonthKey = 0;  // yyyymm

static void clear_days(float* days) {
  for (int i = 0; i < kDaysPerMonth; ++i) {
    days[i] = 0.0f;
  }
}

static uint32_t month_key_from_epoch(time_t epoch) {
  return ((uint32_t)year(epoch) * 100UL) + (uint32_t)month(epoch);
}

static uint8_t day_of_month_from_epoch(time_t epoch) {
  return (uint8_t)day(epoch);
}

static time_t midday_epoch_for_day_number(unsigned long dayNumber) {
  return (time_t)((dayNumber * 86400UL) + 43200UL);
}

static void save_state() {
  EEPROM.put(kAddrMagic, kMagic);
  EEPROM.put(kAddrLastDayNumber, g_lastDayNumber);
  EEPROM.put(kAddrLastEnergy, g_lastEnergyTotal);
  EEPROM.put(kAddrCurrentMonth, g_currentMonthKey);
  EEPROM.put(kAddrPreviousMonth, g_previousMonthKey);
  for (int i = 0; i < kDaysPerMonth; ++i) {
    EEPROM.put(kAddrCurrentDays + i * sizeof(float), g_currentDays[i]);
    EEPROM.put(kAddrPreviousDays + i * sizeof(float), g_previousDays[i]);
  }
  EEPROM.commit();
}

static void reset_state() {
  g_lastDayNumber = 0;
  g_lastEnergyTotal = 0.0f;
  g_currentMonthKey = 0;
  g_previousMonthKey = 0;
  clear_days(g_currentDays);
  clear_days(g_previousDays);
  save_state();
}

static void load_from_eeprom() {
  EEPROM.begin(kEepromSize);

  uint32_t magic = 0;
  EEPROM.get(kAddrMagic, magic);
  if (magic != kMagic) {
    reset_state();
    return;
  }

  EEPROM.get(kAddrLastDayNumber, g_lastDayNumber);
  EEPROM.get(kAddrLastEnergy, g_lastEnergyTotal);
  EEPROM.get(kAddrCurrentMonth, g_currentMonthKey);
  EEPROM.get(kAddrPreviousMonth, g_previousMonthKey);
  for (int i = 0; i < kDaysPerMonth; ++i) {
    EEPROM.get(kAddrCurrentDays + i * sizeof(float), g_currentDays[i]);
    EEPROM.get(kAddrPreviousDays + i * sizeof(float), g_previousDays[i]);
  }
}

static void move_to_new_month(uint32_t newMonthKey) {
  for (int i = 0; i < kDaysPerMonth; ++i) {
    g_previousDays[i] = g_currentDays[i];
  }
  g_previousMonthKey = g_currentMonthKey;
  clear_days(g_currentDays);
  g_currentMonthKey = newMonthKey;
}

static void ensure_current_month(uint32_t monthKey) {
  if (monthKey == 0) {
    return;
  }

  if (g_currentMonthKey == 0) {
    g_currentMonthKey = monthKey;
    return;
  }

  if (g_currentMonthKey != monthKey) {
    move_to_new_month(monthKey);
  }
}

static void record_day(unsigned long dayNumber, float units) {
  time_t dayEpoch = midday_epoch_for_day_number(dayNumber);
  uint32_t monthKey = month_key_from_epoch(dayEpoch);
  uint8_t dayOfMonth = day_of_month_from_epoch(dayEpoch);
  if (dayOfMonth == 0 || dayOfMonth > kDaysPerMonth) {
    return;
  }

  ensure_current_month(monthKey);
  if (monthKey == g_currentMonthKey) {
    g_currentDays[dayOfMonth - 1] = units;
  } else if (monthKey == g_previousMonthKey) {
    g_previousDays[dayOfMonth - 1] = units;
  }
}

static float month_total(const float* days) {
  float total = 0.0f;
  for (int i = 0; i < kDaysPerMonth; ++i) {
    total += days[i];
  }
  return total;
}

static void format_month(char* out, size_t outSize, uint32_t monthKey) {
  if (monthKey == 0) {
    snprintf(out, outSize, "--/----");
    return;
  }

  snprintf(out, outSize, "%02lu/%04lu",
           (unsigned long)(monthKey % 100UL),
           (unsigned long)(monthKey / 100UL));
}

static void display_summary() {
  char currentMonth[8];
  char previousMonth[8];
  char line[21];
  format_month(currentMonth, sizeof(currentMonth), g_currentMonthKey);
  format_month(previousMonth, sizeof(previousMonth), g_previousMonthKey);

  lcd_write_line(0, "Monthly Units kWh");
  snprintf(line, sizeof(line), "Cur %s:%7.2f", currentMonth, month_total(g_currentDays));
  lcd_write_line(1, line);
  snprintf(line, sizeof(line), "Prev%s:%7.2f", previousMonth, month_total(g_previousDays));
  lcd_write_line(2, line);
  lcd_write_line(3, "Daily pages follow");
}

static void display_daily_page(const char* title, uint32_t monthKey, const float* days, int page) {
  char monthText[8];
  char line[21];
  int startDay = (page * 3) + 1;
  format_month(monthText, sizeof(monthText), monthKey);

  snprintf(line, sizeof(line), "%s %s", title, monthText);
  lcd_write_line(0, line);
  for (int row = 0; row < 3; ++row) {
    int dayNumber = startDay + row;
    if (dayNumber > kDaysPerMonth || monthKey == 0) {
      lcd_write_line(row + 1, "");
    } else {
      snprintf(line, sizeof(line), "%02d:%8.2f kWh", dayNumber, days[dayNumber - 1]);
      lcd_write_line(row + 1, line);
    }
  }
}

void daily_tracker_begin(float currentEnergy) {
  load_from_eeprom();

  unsigned long epoch = timekeeper_get_epoch();
  if (epoch == 0 || isnan(currentEnergy)) {
    return;
  }

  if (g_lastDayNumber == 0) {
    g_lastDayNumber = epoch / 86400UL;
    g_lastEnergyTotal = currentEnergy;
    ensure_current_month(month_key_from_epoch((time_t)epoch));
    save_state();
  }
}

void daily_tracker_update(float currentEnergy) {
  unsigned long epoch = timekeeper_get_epoch();
  if (epoch == 0 || isnan(currentEnergy)) {
    return;
  }

  unsigned long currentDayNumber = epoch / 86400UL;
  ensure_current_month(month_key_from_epoch((time_t)epoch));

  if (g_lastDayNumber == 0) {
    g_lastDayNumber = currentDayNumber;
    g_lastEnergyTotal = currentEnergy;
    save_state();
    return;
  }

  if (currentDayNumber <= g_lastDayNumber) {
    return;
  }

  float consumption = currentEnergy - g_lastEnergyTotal;
  if (consumption < 0.0f || isnan(consumption)) {
    consumption = 0.0f;
  }

  record_day(g_lastDayNumber, consumption);
  for (unsigned long dayNumber = g_lastDayNumber + 1; dayNumber < currentDayNumber; ++dayNumber) {
    record_day(dayNumber, 0.0f);
  }

  ensure_current_month(month_key_from_epoch((time_t)epoch));
  g_lastDayNumber = currentDayNumber;
  g_lastEnergyTotal = currentEnergy;
  save_state();
}

void daily_tracker_display() {
  static unsigned long lastSwitch = 0;
  static int page = 0;
  static const int kPagesPerMonth = 11;
  static const int kTotalPages = 1 + (kPagesPerMonth * 2);

  if (millis() - lastSwitch >= 3000) {
    lastSwitch = millis();
    page = (page + 1) % kTotalPages;
  }

  if (page == 0) {
    display_summary();
  } else if (page <= kPagesPerMonth) {
    display_daily_page("Current", g_currentMonthKey, g_currentDays, page - 1);
  } else {
    display_daily_page("Previous", g_previousMonthKey, g_previousDays, page - 1 - kPagesPerMonth);
  }
}

float daily_tracker_today_kwh(float currentEnergy) {
  if (g_lastDayNumber == 0 || isnan(currentEnergy) || timekeeper_get_epoch() == 0) {
    return NAN;
  }
  float used = currentEnergy - g_lastEnergyTotal;
  return used < 0.0f ? 0.0f : used;
}

uint32_t daily_tracker_current_month_key() { return g_currentMonthKey; }
uint32_t daily_tracker_previous_month_key() { return g_previousMonthKey; }
const float* daily_tracker_current_days() { return g_currentDays; }
const float* daily_tracker_previous_days() { return g_previousDays; }
