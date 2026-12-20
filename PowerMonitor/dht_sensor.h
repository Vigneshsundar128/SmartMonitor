#pragma once
void dht_begin();
float dht_get_temperature();
float dht_get_humidity();
// Call from loop(): refreshes the cached reading (blocks ~25 ms, uses delay()).
void dht_update();
// Cached values only, never touch the sensor: safe from async web callbacks.
float dht_cached_temperature();
float dht_cached_humidity();
void sensor_display(); // draws the sensor screen on LCD
