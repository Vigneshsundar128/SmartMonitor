#pragma once
#include <Arduino.h>

void daily_tracker_begin(float currentEnergy);
void daily_tracker_update(float currentEnergy);
void daily_tracker_display();
