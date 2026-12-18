#pragma once

#include <pebble.h>

#define SLOT_COUNT 6
#define SETTINGS_VERSION 8
#define SETTINGS_PERSIST_KEY 1

typedef enum {
  COMP_EMPTY = 0,
  COMP_BATTERY = 1,
  COMP_STEPS = 2,
  COMP_WEATHER_HL = 3,
  COMP_WIND = 4,
  COMP_SUN = 5,
  COMP_DATE = 6,
  COMP_DAY = 7,
  COMP_TEMP = 8,
  COMP_CONDITION = 9,
  COMP_DISTANCE = 10,
  COMP_CALORIES = 11,
  COMP_ACTIVE_MIN = 12,
  COMP_WEEK = 13,
  COMP_WEATHER = 14,
  COMP_FEELS = 15,
  COMP_UV = 16,
  COMP_HUMIDITY = 17,
  COMP_PHONE_BATTERY = 18,
  COMP_ALARM = 19,
  COMP_MONTH = 20,
  COMP_TIME = 21,
  COMP_COUNT
} ComplicationType;

typedef enum {
  DATE_BLOCK_DAY = 0,       // weekday + day of month, e.g. THU 17
  DATE_BLOCK_MONTH_YEAR,    // short month + two-digit year, e.g. DEC 26
  DATE_BLOCK_OFF,           // hide the text and red rule above the minutes
  DATE_BLOCK_COUNT
} DateBlockFormat;

typedef enum {
  WATCH_STYLE_BIG_HOUR = 0,
  WATCH_STYLE_DIGITAL,
  WATCH_STYLE_ANALOG,
  WATCH_STYLE_COUNT
} WatchStyle;

typedef enum {
  COLOR_WHITE = 0,
  COLOR_RED,
  COLOR_YELLOW,
  COLOR_ORANGE,
  COLOR_GREEN,
  COLOR_CYAN,
  COLOR_BLUE,
  COLOR_PURPLE,
  COLOR_LIGHT_GRAY,
  COLOR_COUNT
} AccentColor;

typedef struct {
  uint8_t version;
  uint8_t slots[SLOT_COUNT];
  bool show_ring;
  bool hatch_hours;
  uint8_t above;  // complication above the hour, default empty
  uint8_t below;  // complication below the time, default weather
  uint8_t quiet_top;    // Quiet Time 12 o'clock complication, default battery
  uint8_t quiet_above;  // Quiet Time above-hour complication, default empty
  uint8_t text_color;
  uint8_t accent_color;
  uint8_t icon_color;
  uint8_t date_block;
  uint8_t style;
  // Units received from the Pebble app's system unit preferences.
  uint8_t temp_f;
  uint8_t distance_mi;
  uint8_t wind_unit;  // 0 km/h, 1 mph, 2 m/s, 3 knots
} Settings;

extern Settings g_settings;

void settings_load(void);
void settings_save(void);

// Slot order: 0 = 12 o'clock, then 2, 4, 6, 8 and 10 o'clock.
// The 2 o'clock slot is hidden in Digital - Big Hour style.
int settings_slot_angle(int slot);

GColor settings_text_color(void);
GColor settings_accent_color(void);
GColor settings_icon_color(void);

bool settings_uses_fahrenheit(void);
bool settings_uses_miles(void);
uint8_t settings_wind_unit(void);
