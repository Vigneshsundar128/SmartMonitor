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
#include "settings.h"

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
  settings_process();  // saves settings from the setup page, factory reset, planned restarts
  ota_loop();
}

// Holding the screen button for Config::Portal::kFactoryResetHoldMs erases the settings.
static void check_factory_reset_hold() {
  static unsigned long pressedSince = 0;
  static bool done = false;
  if (digitalRead(BTN_SCREEN_PIN) != LOW) {
    pressedSince = 0;
    return;
  }
  if (pressedSince == 0) {
    pressedSince = millis();
  } else if (!done && millis() - pressedSince >= Config::Portal::kFactoryResetHoldMs) {
    done = true;
    lcd_clear();
    lcd_write_line(0, "Factory reset");
    lcd_write_line(1, "Settings erased");
    lcd_write_line(2, "Restarting...");
    settings_request_factory_reset();
  }
}

static void task_buttons() {
  check_factory_reset_hold();
  lcd_process();
  if (screenToggle) {
    screenToggle = false;
    g_currentScreen = (g_currentScreen + 1) % kScreenCount;
    lcd_clear();
  }
}

// Shown instead of the normal pages while the device has no working Wi-Fi and the hotspot is open.
static void show_setup_screen() {
  char line[21];
  lcd_write_line(0, "WiFi Setup: join");
  lcd_write_line(1, wifi_ap_ssid());
  snprintf(line, sizeof(line), "Pass: %s", Config::Portal::kApPassword);
  lcd_write_line(2, line);
  snprintf(line, sizeof(line), "Open %s", wifi_ap_ip().toString().c_str());
  lcd_write_line(3, line);
}

static void task_display() {
  if (wifi_portal_active() && !wifi_is_connected()) {
    show_setup_screen();
    return;
  }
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

  settings_begin();  // must come first: Wi-Fi, clock and weather read the saved settings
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
