#include "weather.h"
#include "settings.h"

#include <stdio.h>
#include <string.h>

WeatherData g_weather;

#define WEATHER_PERSIST_KEY 2

static void weather_reset(void) {
  memset(&g_weather, 0, sizeof(g_weather));
  g_weather.version = 3;
  g_weather.sunrise_min = -1;
  g_weather.sunset_min = -1;
  g_weather.is_day = 1;
}

void weather_load(void) {
  weather_reset();
  if (persist_exists(WEATHER_PERSIST_KEY)) {
    WeatherData stored;
    int size = persist_read_data(WEATHER_PERSIST_KEY, &stored, sizeof(stored));
    if (size == (int)sizeof(stored) && stored.version == 3) {
      g_weather = stored;
    }
  }
}

static void weather_save(void) {
  persist_write_data(WEATHER_PERSIST_KEY, &g_weather, sizeof(g_weather));
}

bool weather_handle_message(DictionaryIterator *iter) {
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
      g_weather.code = t->value->int32;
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
  if (touched) {
    weather_save();
  }
  return touched;
}

static int c_to_display(int c) {
  if (g_settings.celsius) {
    return c;
  }
  return (c * 9 + (c >= 0 ? 2 : -2)) / 5 + 32;
}

int weather_high(void) { return c_to_display(g_weather.high_c); }
int weather_low(void) { return c_to_display(g_weather.low_c); }

int weather_wind(void) {
  if (g_settings.celsius) {
    return g_weather.wind_kph;
  }
  return (g_weather.wind_kph * 621 + 500) / 1000;
}

const char *weather_condition_text(void) {
  int code = g_weather.code;
  if (!g_weather.valid) {
    return "--";
  }
  if (code == 0) {
    return "CLEAR";
  }
  if (code <= 2) {
    return "PARTLY";
  }
  if (code == 3) {
    return "CLOUDY";
  }
  if (code == 45 || code == 48) {
    return "FOG";
  }
  if (code == 56 || code == 57 || code == 66 || code == 67) {
    return "SLEET";
  }
  if (code >= 51 && code <= 55) {
    return "DRIZZLE";
  }
  if (code >= 61 && code <= 65) {
    return "RAIN";
  }
  if (code >= 71 && code <= 77) {
    return "SNOW";
  }
  if (code >= 80 && code <= 82) {
    return "RAIN";
  }
  if (code == 85 || code == 86) {
    return "SNOW";
  }
  if (code >= 95) {
    return "STORM";
  }
  return "WEATHER";
}

WeatherIcon weather_icon(void) {
  int code = g_weather.code;
  if (code == 0) {
    return g_weather.is_day ? WEATHER_ICON_CLEAR : WEATHER_ICON_NIGHT;
  }
  if (code <= 2) {
    return g_weather.is_day ? WEATHER_ICON_PARTLY
                            : WEATHER_ICON_PARTLY_NIGHT;
  }
  if (code == 3 || code == 45 || code == 48) {
    return code == 3 ? WEATHER_ICON_CLOUDY : WEATHER_ICON_FOG;
  }
  if (code == 56 || code == 57 || code == 66 || code == 67) {
    return WEATHER_ICON_SLEET;
  }
  if (code >= 51 && code <= 55) {
    return WEATHER_ICON_DRIZZLE;
  }
  if (code >= 61 && code <= 65) {
    return WEATHER_ICON_RAIN;
  }
  if (code >= 71 && code <= 77) {
    return WEATHER_ICON_SNOW;
  }
  if (code >= 80 && code <= 82) {
    return WEATHER_ICON_RAIN;
  }
  if (code == 85 || code == 86) {
    return WEATHER_ICON_SNOW;
  }
  if (code >= 95) {
    return WEATHER_ICON_STORM;
  }
  return WEATHER_ICON_CLOUDY;
}

void weather_format_temp(char *buffer, size_t size, int value_c) {
  int value = c_to_display(value_c);
  snprintf(buffer, size, "%d^%s", value, g_settings.celsius ? "C" : "F");
}

void weather_format_wind(char *buffer, size_t size) {
  snprintf(buffer, size, "%d%s", weather_wind(),
           g_settings.celsius ? "KMH" : "MPH");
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
  if (!g_weather.valid || (g_weather.sunrise_min < 0 &&
                           g_weather.sunset_min < 0)) {
    snprintf(buffer, size, "SUN --");
    return;
  }

  int now_min = now->tm_hour * 60 + now->tm_min;
  bool sunrise_next;
  int event_min;

  if (g_weather.sunrise_min >= 0 && now_min < g_weather.sunrise_min) {
    sunrise_next = true;
    event_min = g_weather.sunrise_min;
  } else if (g_weather.sunset_min >= 0 && now_min < g_weather.sunset_min) {
    sunrise_next = false;
    event_min = g_weather.sunset_min;
  } else {
    sunrise_next = true;
    event_min = g_weather.sunrise_min;
  }

  char time[12];
  format_hm(time, sizeof(time), event_min);
  snprintf(buffer, size, "%s %s", sunrise_next ? "RISE" : "SET", time);
}
