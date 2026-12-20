#pragma once
// Small cooperative task scheduler for the single-threaded ESP8266 Arduino core.
//
// Each task is a function that runs every `intervalMs`. Tasks must return quickly: no
// waiting inside a task (no delay(), no blocking network calls). The scheduler feeds the
// watchdog between tasks, times every run and counts runs that exceed the task's budget,
// so a slow task shows up in /api/status instead of silently starving the others.
//
// The task split mirrors the FreeRTOS design in README.md (Ecosystem architecture), so moving to an ESP32
// later means wrapping each task function in a FreeRTOS task.
#include <stdint.h>

typedef void (*TaskFn)();

struct TaskInfo {
  const char* name;
  TaskFn fn;
  uint32_t intervalMs;
  uint32_t budgetUs;    // a run longer than this counts as an overrun
  uint32_t lastRunMs;
  uint32_t runs;
  uint32_t lastUs;      // duration of the latest run
  uint32_t maxUs;       // longest run since boot
  uint32_t overruns;
};

static const uint8_t kMaxTasks = 12;

// Registers a task. Returns false if the table is full. The first run happens on the first
// scheduler_run() call, then every intervalMs.
bool scheduler_add(const char* name, TaskFn fn, uint32_t intervalMs, uint32_t budgetUs);

// Call from loop(): runs every task that is due.
void scheduler_run();

uint8_t scheduler_task_count();
const TaskInfo& scheduler_task(uint8_t index);
