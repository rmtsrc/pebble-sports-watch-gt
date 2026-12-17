#include "weather.h"
#include "settings.h"

#include <stdio.h>
#include <string.h>

WeatherData g_weather;

#define WEATHER_PERSIST_KEY 2

static void weather_reset(void) {
  memset(&g_weather, 0, sizeof(g_weather));
  g_weather.version = 6;
  g_weather.sunrise_min = -1;
  g_weather.sunset_min = -1;
  g_weather.is_day = 1;
  g_weather.feels_c = WEATHER_TEMP_UNKNOWN;
  g_weather.uv = -1;
  g_weather.humidity = -1;
}

void weather_load(void) {
  weather_reset();
  if (persist_exists(WEATHER_PERSIST_KEY)) {
    WeatherData stored;
    int size = persist_read_data(WEATHER_PERSIST_KEY, &stored, sizeof(stored));
    if (size == (int)sizeof(stored) && stored.version == 6) {
      g_weather = stored;
    }
  }
}

static void weather_save(void) {
  persist_write_data(WEATHER_PERSIST_KEY, &g_weather, sizeof(g_weather));
}

static bool weather_equal(const WeatherData *a, const WeatherData *b) {
  return a->version == b->version &&
         a->valid == b->valid &&
         a->is_day == b->is_day &&
         a->condition == b->condition &&
         a->temp_c == b->temp_c &&
         a->high_c == b->high_c &&
         a->low_c == b->low_c &&
         a->feels_c == b->feels_c &&
         a->precip == b->precip &&
         a->wind_kph == b->wind_kph &&
         a->wind_deg == b->wind_deg &&
         a->uv == b->uv &&
         a->humidity == b->humidity &&
         a->sunrise_min == b->sunrise_min &&
         a->sunset_min == b->sunset_min;
}

bool weather_handle_message(DictionaryIterator *iter) {
  WeatherData old = g_weather;
  bool touched = false;
  Tuple *t = dict_read_first(iter);
  while (t) {
    if (t->key == MESSAGE_KEY_WeatherTemp) {
      g_weather.temp_c = t->value->int32;
      touched = true;
    } else if (t->key == MESSAGE_KEY_WeatherHigh) {
      g_weather.high_c = t->value->int32;
      touched = true;
    } else if (t->key == MESSAGE_KEY_WeatherLow) {
      g_weather.low_c = t->value->int32;
      touched = true;
    } else if (t->key == MESSAGE_KEY_WeatherCode) {
      g_weather.condition = t->value->int32;
      touched = true;
    } else if (t->key == MESSAGE_KEY_WeatherIsDay) {
      g_weather.is_day = t->value->int32;
      touched = true;
    } else if (t->key == MESSAGE_KEY_WeatherPrecip) {
      g_weather.precip = t->value->int32;
      touched = true;
    } else if (t->key == MESSAGE_KEY_WeatherWindKph) {
      g_weather.wind_kph = t->value->int32;
      touched = true;
    } else if (t->key == MESSAGE_KEY_WeatherWindDeg) {
      g_weather.wind_deg = t->value->int32;
      touched = true;
    } else if (t->key == MESSAGE_KEY_WeatherFeels) {
      g_weather.feels_c = t->value->int32;
      touched = true;
    } else if (t->key == MESSAGE_KEY_WeatherUv) {
      g_weather.uv = (int8_t)t->value->int32;
      touched = true;
    } else if (t->key == MESSAGE_KEY_WeatherHumidity) {
      g_weather.humidity = (int8_t)t->value->int32;
      touched = true;
    } else if (t->key == MESSAGE_KEY_WeatherSunrise) {
      g_weather.sunrise_min = t->value->int32;
      touched = true;
    } else if (t->key == MESSAGE_KEY_WeatherSunset) {
      g_weather.sunset_min = t->value->int32;
      touched = true;
    } else if (t->key == MESSAGE_KEY_WeatherValid) {
      g_weather.valid = t->value->int32;
      touched = true;
    }
    t = dict_read_next(iter);
  }
  if (touched && !weather_equal(&old, &g_weather)) {
    weather_save();
    return true;
  }
  return false;
}

static int c_to_display(int c) {
  if (!settings_uses_fahrenheit()) {
    return c;
  }
  return (c * 9 + (c >= 0 ? 2 : -2)) / 5 + 32;
}

int weather_high(void) { return c_to_display(g_weather.high_c); }
int weather_low(void) { return c_to_display(g_weather.low_c); }

int weather_wind(void) {
  int kph = g_weather.wind_kph;
  switch (settings_wind_unit()) {
    case 1:
      return (kph * 621 + 500) / 1000;
    case 2:
      return (kph * 10 + 18) / 36;
    case 3:
      return (kph * 54 + 50) / 100;
    default:
      return kph;
  }
}

const char *weather_condition_text(void) {
  if (!g_weather.valid) {
    return "--";
  }
  switch (g_weather.condition) {
    case WEATHER_CONDITION_SUN:
      return "CLEAR";
    case WEATHER_CONDITION_PARTLY_CLOUDY:
      return "PARTLY";
    case WEATHER_CONDITION_CLOUDY:
      return "CLOUDY";
    case WEATHER_CONDITION_LIGHT_RAIN:
    case WEATHER_CONDITION_HEAVY_RAIN:
      return "RAIN";
    case WEATHER_CONDITION_LIGHT_SNOW:
    case WEATHER_CONDITION_HEAVY_SNOW:
      return "SNOW";
    case WEATHER_CONDITION_RAIN_AND_SNOW:
      return "SLEET";
    case WEATHER_CONDITION_UNKNOWN:
    default:
      return "WEATHER";
  }
}

WeatherIcon weather_icon(void) {
  switch (g_weather.condition) {
    case WEATHER_CONDITION_SUN:
      return g_weather.is_day ? WEATHER_ICON_CLEAR : WEATHER_ICON_NIGHT;
    case WEATHER_CONDITION_PARTLY_CLOUDY:
      return g_weather.is_day ? WEATHER_ICON_PARTLY
                              : WEATHER_ICON_PARTLY_NIGHT;
    case WEATHER_CONDITION_LIGHT_RAIN:
      return WEATHER_ICON_LIGHT_RAIN;
    case WEATHER_CONDITION_HEAVY_RAIN:
      return WEATHER_ICON_HEAVY_RAIN;
    case WEATHER_CONDITION_LIGHT_SNOW:
      return WEATHER_ICON_LIGHT_SNOW;
    case WEATHER_CONDITION_HEAVY_SNOW:
      return WEATHER_ICON_HEAVY_SNOW;
    case WEATHER_CONDITION_RAIN_AND_SNOW:
      return WEATHER_ICON_SLEET;
    case WEATHER_CONDITION_CLOUDY:
    case WEATHER_CONDITION_UNKNOWN:
    default:
      return WEATHER_ICON_CLOUDY;
  }
}

void weather_format_temp(char *buffer, size_t size, int value_c) {
  int value = c_to_display(value_c);
  snprintf(buffer, size, "%d^%s", value,
           settings_uses_fahrenheit() ? "F" : "C");
}

void weather_format_feels(char *buffer, size_t size) {
  if (!g_weather.valid || g_weather.feels_c == WEATHER_TEMP_UNKNOWN) {
    snprintf(buffer, size, "FEEL --");
    return;
  }
  char temp[12];
  weather_format_temp(temp, sizeof(temp), g_weather.feels_c);
  snprintf(buffer, size, "FEEL %s", temp);
}

void weather_format_wind(char *buffer, size_t size) {
  static const char *units[4] = {"KMH", "MPH", "M/S", "KN"};
  uint8_t unit = settings_wind_unit();
  if (unit >= 4) {
    unit = 0;
  }
  snprintf(buffer, size, "%d%s", weather_wind(), units[unit]);
}

void weather_format_wind_direction(char *buffer, size_t size) {
  static const char *dirs[8] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
  int deg = ((g_weather.wind_deg % 360) + 360) % 360;
  int idx = ((deg + 22) / 45) % 8;
  snprintf(buffer, size, "%s", dirs[idx]);
}

static void format_hm(char *buffer, size_t size, int minutes) {
  if (minutes < 0) {
    snprintf(buffer, size, "--");
    return;
  }
  int hour = (minutes / 60) % 24;
  int minute = minutes % 60;
  if (clock_is_24h_style()) {
    snprintf(buffer, size, "%02d:%02d", hour, minute);
  } else {
    char suffix = hour < 12 ? 'A' : 'P';
    int h12 = hour % 12;
    if (h12 == 0) {
      h12 = 12;
    }
    snprintf(buffer, size, "%d:%02d%c", h12, minute, suffix);
  }
}

void weather_format_sun(char *buffer, size_t size, struct tm *now) {
  (void)now;
  if (!g_weather.valid || (g_weather.sunrise_min < 0 &&
                           g_weather.sunset_min < 0)) {
    snprintf(buffer, size, "SUN --");
    return;
  }

  int32_t now_min = (int32_t)(time(NULL) / 60);
  bool sunrise_next;
  int32_t event_min;
  bool rise_future = g_weather.sunrise_min > now_min;
  bool set_future = g_weather.sunset_min > now_min;

  if (rise_future && set_future) {
    sunrise_next = g_weather.sunrise_min <= g_weather.sunset_min;
    event_min = sunrise_next ? g_weather.sunrise_min : g_weather.sunset_min;
  } else if (rise_future) {
    sunrise_next = true;
    event_min = g_weather.sunrise_min;
  } else if (set_future) {
    sunrise_next = false;
    event_min = g_weather.sunset_min;
  } else {
    // Both events have already passed, so the cached data is stale. Show the
    // later one rather than a time from yesterday.
    sunrise_next = g_weather.sunrise_min >= g_weather.sunset_min;
    event_min = sunrise_next ? g_weather.sunrise_min : g_weather.sunset_min;
  }

  char time[12];
  time_t event_time = (time_t)event_min * 60;
  struct tm *event_tm = localtime(&event_time);
  if (event_tm) {
    format_hm(time, sizeof(time), event_tm->tm_hour * 60 + event_tm->tm_min);
  } else {
    snprintf(time, sizeof(time), "--");
  }
  snprintf(buffer, size, "%s %s", sunrise_next ? "RISE" : "SET", time);
}
