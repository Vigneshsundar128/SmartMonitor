#pragma once
void timekeeper_begin();
void timekeeper_update();
void timekeeper_display();
bool timekeeper_is_synced();
// Returns current epoch time (seconds) or 0 if not synced
unsigned long timekeeper_get_epoch();
