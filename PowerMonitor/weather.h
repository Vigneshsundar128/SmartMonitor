#pragma once
#include <stdint.h>

// Latest weather snapshot fetched from OpenWeatherMap.
struct WeatherData {
  bool valid;
  float temp;        // degrees C (with units=metric)
  float feelsLike;   // degrees C
  int humidity;      // %
  float windSpeed;   // m/s
  char desc[32];     // e.g. "scattered clouds"
  char condition[16];  // e.g. "Clouds"
  char icon[4];      // e.g. "03d"
  char city[32];
  uint32_t sunrise;  // local epoch seconds (UTC + city offset), 0 if unknown
  uint32_t sunset;   // local epoch seconds, 0 if unknown
  unsigned long updatedMs;  // millis() of the last successful update
};

void weather_begin();
void weather_update();
const WeatherData& weather_get();

// Convenience accessors used by the LCD screens.
float weather_get_temp();
int weather_get_humidity();
const char* weather_get_desc();
bool weather_has_data();
