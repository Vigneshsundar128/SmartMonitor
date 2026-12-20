#include <Arduino.h>
#include "wifi_manager.h"
#include "ota_manager.h"
#include "lcd_display.h"
#include "dht_sensor.h"
#include "pzem_driver.h"
#include "weather.h"
#include "webserver.h"
#include "timekeeper.h"
#include "config.h"
#include "daily_tracker.h"
#include "watchdog.h"
#include "scheduler.h"

// Application-wide globals
extern volatile bool screenToggle;
extern volatile bool LCD_LED;

void IRAM_ATTR onScreenButton();  // implemented in lcd_display
void IRAM_ATTR onBacklightButton();

static const int kScreenCount = 5;
static int g_currentScreen = 0;

// ---------- Tasks (each returns quickly; see scheduler.h) ----------

static void task_network() {
  wifi_update();
  ota_loop();
}

static void task_buttons() {
  lcd_process();
  if (screenToggle) {
    screenToggle = false;
    g_currentScreen = (g_currentScreen + 1) % kScreenCount;
    lcd_clear();
  }
}

static void task_display() {
  switch (g_currentScreen) {
    case 0: timekeeper_display(); break;
    case 1: energy_display(); break;
    case 2: sensor_display(); break;
    case 3: daily_tracker_display(); break;
    case 4: device_info_display(); break;
  }
}

static void task_meter() {
  pzem_update();
  // the daily tracker uses the latest energy reading to detect the day change
  daily_tracker_update(pzem_get_energy());
}

static void task_indoor_sensor() {
  dht_update();  // keeps the cached reading fresh for the LCD and the web API
}

static void task_weather() {
  static bool fetchedOnce = false;
  static unsigned long lastFetch = 0;
  if (!wifi_is_connected()) {
    return;
  }
  if (!fetchedOnce || millis() - lastFetch >= Config::Weather::kRefreshIntervalMs) {
    fetchedOnce = true;
    lastFetch = millis();
    weather_update();  // network call: can take a few seconds, has its own timeouts
  }
}

void setup() {
  Serial.begin(115200);
  delay(100);
  watchdog_begin();

  lcd_init();
  lcd_clear();
  watchdog_feed();

  wifi_begin();
  ota_setup();
  timekeeper_begin();
  dht_begin();
  pzem_begin();
  weather_begin();
  watchdog_feed();

  pinMode(BTN_SCREEN_PIN, INPUT_PULLUP);
  pinMode(BTN_LED_PIN, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(BTN_SCREEN_PIN), onScreenButton, FALLING);
  attachInterrupt(digitalPinToInterrupt(BTN_LED_PIN), onBacklightButton, FALLING);

  show_screen(0);
  webserver_begin();
  daily_tracker_begin(pzem_get_energy());

  //             name       function            period ms  budget us
  scheduler_add("network", task_network,        100,       20000);
  scheduler_add("buttons", task_buttons,        20,        5000);
  scheduler_add("display", task_display,        500,       60000);   // I2C LCD writes are slow
  scheduler_add("meter",   task_meter,          1000,      300000);  // PZEM Modbus over SoftwareSerial
  scheduler_add("dht",     task_indoor_sensor,  Config::Sensors::kDhtMinReadIntervalMs, 30000);
  scheduler_add("time",    timekeeper_update,   1000,      5000);
  scheduler_add("weather", task_weather,        1000,      6000000); // HTTPS fetch, up to 2 x 5 s timeouts
  watchdog_feed();
}

void loop() {
  scheduler_run();
  delay(5);  // idle: lets the Wi-Fi stack run and saves power
}
