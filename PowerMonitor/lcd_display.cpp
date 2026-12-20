#include "lcd_display.h"
#include <LiquidCrystal_I2C.h>
#include <stdarg.h>
#include <string.h>
#include <ESP8266WiFi.h> 
#include "config.h"

LiquidCrystal_I2C lcd(0x27,20,4);

volatile bool screenToggle = false;
volatile bool LCD_LED = true;
volatile bool backlightToggleRequested = false;
static volatile unsigned long lastScreenPress = 0;
static volatile unsigned long lastBacklightPress = 0;
const unsigned long debounceDelay = 500;
static char lcdLineCache[4][21];

byte rightArrow[8] = {0b00000,0b00100,0b00010,0b11111,0b00010,0b00100,0b00000,0b00000};
byte clockSymbol[8] = {0b00000,0b01110,0b10101,0b10111,0b10001,0b01110,0b00000,0b00000};
byte smilesymbol[8] = {0b00000,0b01010,0b01010,0b00000,0b00000,0b10001,0b01110,0b00000};
byte lightningSymbol[8] = {0b00100,0b01100,0b11110,0b00110,0b01100,0b11100,0b01000,0b00000};

static void reset_line_cache() {
  for (uint8_t row = 0; row < 4; ++row) {
    lcdLineCache[row][0] = '\0';
  }
}

void lcd_init() {
  lcd.init();
  lcd.backlight();
  lcd.createChar(1, rightArrow);
  lcd.createChar(2, clockSymbol);
  lcd.createChar(3, smilesymbol);
  lcd.createChar(4, lightningSymbol);
  reset_line_cache();
}

void lcd_clear() {
  lcd.clear();
  reset_line_cache();
}

void lcd_process() {
  if (!backlightToggleRequested) {
    return;
  }

  noInterrupts();
  backlightToggleRequested = false;
  LCD_LED = !LCD_LED;
  interrupts();

  if (LCD_LED) {
    lcd.backlight();
  } else {
    lcd.noBacklight();
  }
}

void lcd_backlight(bool on) { if (on) lcd.backlight(); else lcd.noBacklight(); }
void lcd_print(const char* s) { lcd.print(s); }
void lcd_set_cursor(uint8_t c, uint8_t r) { lcd.setCursor(c,r); }
void lcd_write_custom(uint8_t id) { lcd.write(byte(id)); }

void lcd_printf(const char* fmt, ...) {
  char buf[64];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  lcd.print(buf);
}

void lcd_write_line(uint8_t row, const char* text) {
  if (row >= 4) {
    return;
  }

  char padded[21];
  size_t len = strlen(text);
  for (uint8_t i = 0; i < 20; ++i) {
    padded[i] = (i < len) ? text[i] : ' ';
  }
  padded[20] = '\0';

  if (strncmp(lcdLineCache[row], padded, 20) == 0) {
    return;
  }

  lcd.setCursor(0, row);
  lcd.print(padded);
  strncpy(lcdLineCache[row], padded, sizeof(lcdLineCache[row]));
  lcdLineCache[row][20] = '\0';
}

void lcd_write_line(uint8_t row, const String& text) {
  lcd_write_line(row, text.c_str());
}

// Interrupt handlers
void IRAM_ATTR onScreenButton() {
  unsigned long currentTime = millis();
  if (currentTime - lastScreenPress > debounceDelay) {
    screenToggle = true;
    lastScreenPress = currentTime;
  }
}

void IRAM_ATTR onBacklightButton() {
  unsigned long currentTime = millis();
  if (currentTime - lastBacklightPress > debounceDelay) {
    backlightToggleRequested = true;
    lastBacklightPress = currentTime;
  }
}

void show_screen(int screen) {
  // placeholder: actual screen drawing is handled in modules
  switch (screen) {
    case 0: // time screen drawn by timekeeper
      break;
    case 1: // energy drawn by pzem module
      break;
    case 2: // sensor drawn by dht module
      break;
    case 3: // device info
      device_info_display();
      break;
  }
}

void device_info_display() {
  char line[21];
  lcd_write_line(0, "    Device INFO");
  snprintf(line, sizeof(line), "IP:%s", WiFi.localIP().toString().c_str());
  lcd_write_line(1, line);
  snprintf(line, sizeof(line), "MAC:%s", WiFi.macAddress().c_str());
  lcd_write_line(2, line);
  snprintf(line, sizeof(line), "Firmware ver %s", Config::Device::kFirmwareVersion);
  lcd_write_line(3, line);
}
