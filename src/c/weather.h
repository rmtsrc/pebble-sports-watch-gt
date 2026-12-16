#pragma once

#include <pebble.h>

// Condition codes from the Pebble weather plugin's `condition_code` property.
typedef enum {
  WEATHER_CONDITION_UNKNOWN = 0,
  WEATHER_CONDITION_SUN,
  WEATHER_CONDITION_PARTLY_CLOUDY,
  WEATHER_CONDITION_CLOUDY,
  WEATHER_CONDITION_LIGHT_RAIN,
  WEATHER_CONDITION_HEAVY_RAIN,
  WEATHER_CONDITION_LIGHT_SNOW,
  WEATHER_CONDITION_HEAVY_SNOW,
  WEATHER_CONDITION_RAIN_AND_SNOW
} WeatherCondition;

#define WEATHER_TEMP_UNKNOWN (-1000)

typedef struct {
  uint8_t version;
  uint8_t valid;
  uint8_t is_day;
  uint8_t condition;
  int16_t temp_c;
  int16_t high_c;
  int16_t low_c;
  int16_t feels_c;
  uint8_t precip;
  int16_t wind_kph;
  int16_t wind_deg;
  int8_t uv;        // -1 when unavailable
  int8_t humidity;  // -1 when unavailable
  // Next sunrise and sunset as minutes since the Unix epoch (UTC).
  int32_t sunrise_min;
  int32_t sunset_min;
} WeatherData;

typedef enum {
  WEATHER_ICON_CLEAR = 0,
  WEATHER_ICON_PARTLY,
  WEATHER_ICON_CLOUDY,
  WEATHER_ICON_LIGHT_RAIN,
  WEATHER_ICON_HEAVY_RAIN,
  WEATHER_ICON_LIGHT_SNOW,
  WEATHER_ICON_HEAVY_SNOW,
  WEATHER_ICON_NIGHT,
  WEATHER_ICON_PARTLY_NIGHT,
  WEATHER_ICON_SLEET
} WeatherIcon;

extern WeatherData g_weather;

void weather_load(void);
bool weather_handle_message(DictionaryIterator *iter);
int weather_high(void);
int weather_low(void);
int weather_wind(void);
const char *weather_condition_text(void);
WeatherIcon weather_icon(void);
void weather_format_temp(char *buffer, size_t size, int value_c);
void weather_format_feels(char *buffer, size_t size);
void weather_format_wind(char *buffer, size_t size);
void weather_format_wind_direction(char *buffer, size_t size);
void weather_format_sun(char *buffer, size_t size, struct tm *now);
