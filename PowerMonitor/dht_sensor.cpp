#include "dht_sensor.h"
#include <DHT.h>
#include "lcd_display.h"
#include "weather.h" // to show internet weather strings
#include "config.h"

#define DHTTYPE DHT11
static const uint8_t DHTPin = D3;
static DHT dht(DHTPin, DHTTYPE);

static float g_temp = NAN;
static float g_hum = NAN;
static unsigned long g_lastReadMs = 0;

static void update_dht_cache() {
  if (g_lastReadMs != 0 && millis() - g_lastReadMs < Config::Sensors::kDhtMinReadIntervalMs) {
    return;
  }

  g_lastReadMs = millis();
  float nextTemp = dht.readTemperature();
  float nextHum = dht.readHumidity();
  if (!isnan(nextTemp)) {
    g_temp = nextTemp;
  }
  if (!isnan(nextHum)) {
    g_hum = nextHum;
  }
}

void dht_begin() {
  dht.begin();
}

void dht_update() {
  update_dht_cache();
}

float dht_cached_temperature() { return g_temp; }
float dht_cached_humidity() { return g_hum; }

float dht_get_temperature() {
  update_dht_cache();
  return g_temp;
}

float dht_get_humidity() {
  update_dht_cache();
  return g_hum;
}

void sensor_display() {
  float localTemp = dht_get_temperature();
  float localHum  = dht_get_humidity();
  char line[21];
  const char* remoteDesc = weather_get_desc();

  lcd_write_line(0, "Weather        Ch,IN");

  if (isnan(localTemp) || isnan(localHum)) {
    snprintf(line, sizeof(line), "L%cSensor Error", 1);
  } else {
    snprintf(line, sizeof(line), "L%cT:%2d%cC H:%2d%%", 1, (int)localTemp, 223, (int)localHum);
  }
  lcd_write_line(1, line);

  if (weather_has_data()) {
    snprintf(line, sizeof(line), "S%cT:%2d%cC H:%2d%%", 1, (int)weather_get_temp(), 223, (int)weather_get_humidity());
  } else {
    snprintf(line, sizeof(line), "S%cWeather Offline", 1);
  }
  lcd_write_line(2, line);

  snprintf(line, sizeof(line), "%c%s", 1, remoteDesc);
  lcd_write_line(3, line);
}
