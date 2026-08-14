#include "pzem_driver.h"
#include "lcd_display.h"
#include <SoftwareSerial.h>
#include <PZEM004Tv30.h>
#include "watchdog.h"

static SoftwareSerial pzemSerial(D6, D7); // RX, TX
static PZEM004Tv30 pzem(pzemSerial);

// internal storage
static float g_voltage=NAN, g_current=NAN, g_power=NAN, g_energy=NAN, g_frequency=NAN, g_pf=NAN;
static bool g_hasValidData = false;

static bool valid_range(float value, float minValue, float maxValue) {
  return !isnan(value) && value >= minValue && value <= maxValue;
}

void pzem_begin() {
  pzemSerial.begin(9600);
  // optionally verify communication here
}

void pzem_update() {
  // read periodically
  watchdog_feed();
  float voltage = pzem.voltage();
  watchdog_feed();
  float current = pzem.current();
  watchdog_feed();
  float power = pzem.power();
  watchdog_feed();
  float energy = pzem.energy();
  watchdog_feed();
  float frequency = pzem.frequency();
  watchdog_feed();
  float pf = pzem.pf();
  watchdog_feed();

  bool goodRead =
      valid_range(voltage, 0.0f, 300.0f) &&
      valid_range(current, 0.0f, 120.0f) &&
      valid_range(power, 0.0f, 30000.0f) &&
      valid_range(energy, 0.0f, 999999.0f) &&
      valid_range(frequency, 40.0f, 70.0f) &&
      valid_range(pf, 0.0f, 1.0f);

  if (!goodRead) {
    Serial.println("PZEM read rejected; keeping last valid values");
    return;
  }

  g_voltage = voltage;
  g_current = current;
  g_power = power;
  g_energy = energy;
  g_frequency = frequency;
  g_pf = pf;
  g_hasValidData = true;
}

float pzem_get_voltage() { return g_voltage; }
float pzem_get_current() { return g_current; }
float pzem_get_power() { return g_power; }
float pzem_get_energy() { return g_energy; }
float pzem_get_frequency() { return g_frequency; }
float pzem_get_pf() { return g_pf; }
bool pzem_has_valid_data() { return g_hasValidData; }

// wrapper used by display
void energy_display() {
  char line[21];

  snprintf(line, sizeof(line), "Energy Meter %c", 4);
  lcd_write_line(0, line);

  if (!pzem_has_valid_data()) {
    lcd_write_line(1, "PZEM Offline");
    lcd_write_line(2, "Check RX/TX/Power");
    lcd_write_line(3, "Keeping safe state");
    return;
  }

  snprintf(line, sizeof(line), "V:%5.1f C:%5.2f", pzem_get_voltage(), pzem_get_current());
  lcd_write_line(1, line);

  snprintf(line, sizeof(line), "P:%5.1f E:%5.1f", pzem_get_power(), pzem_get_energy());
  lcd_write_line(2, line);

  snprintf(line, sizeof(line), "F:%4.1f PF:%4.2f", pzem_get_frequency(), pzem_get_pf());
  lcd_write_line(3, line);
}
