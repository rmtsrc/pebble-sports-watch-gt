#pragma once

#include <pebble.h>

typedef struct {
  uint8_t version;
  uint8_t valid;
  uint8_t is_day;
  int16_t temp_c;
  int16_t high_c;
  int16_t low_c;
  uint8_t code;
  uint8_t precip;
  int16_t wind_kph;
  int16_t wind_deg;
  int16_t sunrise_min;
  int16_t sunset_min;
} WeatherData;

typedef enum {
  WEATHER_ICON_CLEAR = 0,
  WEATHER_ICON_PARTLY,
  WEATHER_ICON_CLOUDY,
  WEATHER_ICON_RAIN,
  WEATHER_ICON_SNOW,
  WEATHER_ICON_STORM,
  WEATHER_ICON_FOG,
  WEATHER_ICON_NIGHT,
  WEATHER_ICON_PARTLY_NIGHT,
  WEATHER_ICON_DRIZZLE,
  WEATHER_ICON_SLEET
} WeatherIcon;

extern WeatherData g_weather;

void weather_load(void);

// Returns true when the message contained any weather key.
bool weather_handle_message(DictionaryIterator *iter);

int weather_high(void);
int weather_low(void);
int weather_wind(void);

const char *weather_condition_text(void);
WeatherIcon weather_icon(void);

// Temperature/wind formatting, honouring the current unit setting.
void weather_format_temp(char *buffer, size_t size, int value_c);
void weather_format_wind(char *buffer, size_t size);

// Next sun event, e.g. "SET 15:54" / "RISE 07:12".
void weather_format_sun(char *buffer, size_t size, struct tm *now);

// "13KMH" and "SW".
void weather_format_wind_direction(char *buffer, size_t size);
