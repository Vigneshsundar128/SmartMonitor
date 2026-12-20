#include "scheduler.h"
#include <Arduino.h>
#include "watchdog.h"

static TaskInfo g_tasks[kMaxTasks];
static uint8_t g_count = 0;

bool scheduler_add(const char* name, TaskFn fn, uint32_t intervalMs, uint32_t budgetUs) {
  if (g_count >= kMaxTasks || fn == nullptr) {
    return false;
  }
  TaskInfo& t = g_tasks[g_count++];
  t = TaskInfo();
  t.name = name;
  t.fn = fn;
  t.intervalMs = intervalMs;
  t.budgetUs = budgetUs;
  t.lastRunMs = millis() - intervalMs;  // due at once
  return true;
}

void scheduler_run() {
  for (uint8_t i = 0; i < g_count; ++i) {
    TaskInfo& t = g_tasks[i];
    const uint32_t now = millis();
    if (now - t.lastRunMs < t.intervalMs) {
      continue;
    }
    // Schedule from "now", not lastRunMs + interval: after a long stall a task runs once,
    // not several times in a burst to catch up.
    t.lastRunMs = now;

    watchdog_feed();
    const uint32_t start = micros();
    t.fn();
    const uint32_t took = micros() - start;

    t.runs++;
    t.lastUs = took;
    if (took > t.maxUs) t.maxUs = took;
    if (took > t.budgetUs) {
      t.overruns++;
      // Log the first overrun and then every 100th, so a chronic offender cannot flood Serial.
      if (t.overruns == 1 || t.overruns % 100 == 0) {
        Serial.printf("Task '%s' overran: %lu us (budget %lu us, %lu overruns)\n", t.name,
                      (unsigned long)took, (unsigned long)t.budgetUs, (unsigned long)t.overruns);
      }
    }
    yield();  // let the Wi-Fi stack run between tasks
  }
  watchdog_feed();
}

uint8_t scheduler_task_count() { return g_count; }

const TaskInfo& scheduler_task(uint8_t index) {
  return g_tasks[index < g_count ? index : 0];
}
