#include "complications.h"

#include <stdio.h>

#include "phone.h"
#include "settings.h"
#include "weather.h"

static const char *k_day_names[7] = {"SUN", "MON", "TUE", "WED",
                                     "THU", "FRI", "SAT"};
static const char *k_month_names[12] = {"JANUARY", "FEBRUARY", "MARCH",
                                        "APRIL", "MAY", "JUNE", "JULY",
                                        "AUGUST", "SEPTEMBER", "OCTOBER",
                                        "NOVEMBER", "DECEMBER"};
static const char *k_month_short_names[12] = {
    "JAN", "FEB", "MAR", "APR", "MAY", "JUN",
    "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};

static BatteryChargeState s_battery_state;
static bool s_battery_state_valid;
static bool s_battery_listening;
static bool s_battery_dirty;

static void battery_state_callback(BatteryChargeState state) {
  s_battery_state = state;
  s_battery_state_valid = true;
  s_battery_dirty = true;
}

enum {
  WEATHER_FIELD_TEMP = 1 << 0,
  WEATHER_FIELD_HIGH = 1 << 1,
  WEATHER_FIELD_LOW = 1 << 2,
  WEATHER_FIELD_CONDITION = 1 << 3,
  WEATHER_FIELD_PRECIP = 1 << 4,
  WEATHER_FIELD_SUN = 1 << 5,
  WEATHER_FIELD_FEELS = 1 << 6,
  WEATHER_FIELD_UV = 1 << 7,
  WEATHER_FIELD_HUMIDITY = 1 << 8,
  WEATHER_FIELD_WIND = 1 << 9
};

static uint16_t weather_fields_for(uint8_t type) {
  switch (type) {
    case COMP_WEATHER_HL:
      return WEATHER_FIELD_HIGH | WEATHER_FIELD_LOW |
             WEATHER_FIELD_PRECIP;
    case COMP_WIND:
      return WEATHER_FIELD_WIND;
    case COMP_SUN:
      return WEATHER_FIELD_SUN;
    case COMP_TEMP:
      return WEATHER_FIELD_TEMP;
    case COMP_CONDITION:
      return WEATHER_FIELD_CONDITION;
    case COMP_WEATHER:
      return WEATHER_FIELD_TEMP | WEATHER_FIELD_CONDITION |
             WEATHER_FIELD_SUN;
    case COMP_FEELS:
      return WEATHER_FIELD_FEELS;
    case COMP_UV:
      return WEATHER_FIELD_UV;
    case COMP_HUMIDITY:
      return WEATHER_FIELD_HUMIDITY;
    default:
      return 0;
  }
}

static bool complication_uses_units(uint8_t type) {
  switch (type) {
    case COMP_WEATHER_HL:
    case COMP_WIND:
    case COMP_TEMP:
    case COMP_WEATHER:
    case COMP_FEELS:
    case COMP_DISTANCE:
      return true;
    default:
      return false;
  }
}

bool complication_uses_weather(uint8_t type) {
  return weather_fields_for(type) != 0;
}

static void accumulate_needs(uint8_t type, ComplicationNeeds *needs) {
  uint16_t fields = weather_fields_for(type);
  if (fields) {
    needs->weather = true;
    needs->weather_fields |= fields;
  }
  if (complication_uses_units(type)) {
    needs->units = true;
  }
  if (type == COMP_PHONE_BATTERY) {
    needs->phone = true;
  }
  if (type == COMP_BATTERY) {
    needs->battery = true;
  }
}

ComplicationNeeds complications_get_needs(bool quiet) {
  ComplicationNeeds needs = {false, false, false, false, 0};
  // Quiet Time uses its own two-slot set: 12 o'clock and above the hour.
  // Every other complication is hidden during Quiet Time.
  if (quiet) {
    accumulate_needs(g_settings.quiet_top, &needs);
    accumulate_needs(g_settings.quiet_above, &needs);
    return needs;
  }
  for (int i = 0; i < SLOT_COUNT; i++) {
    if (i == 1 && g_settings.style == WATCH_STYLE_BIG_HOUR) {
      continue;  // The 2 o'clock slot is hidden only in Big Hour style.
    }
    accumulate_needs(g_settings.slots[i], &needs);
  }
  accumulate_needs(g_settings.above, &needs);
  accumulate_needs(g_settings.below, &needs);
  return needs;
}

void complications_update_battery_listener(bool quiet) {
  bool should_listen = complications_get_needs(quiet).battery;
  if (should_listen == s_battery_listening) {
    return;
  }
  if (should_listen) {
    s_battery_state = battery_state_service_peek();
    s_battery_state_valid = true;
    s_battery_dirty = false;
    battery_state_service_subscribe(battery_state_callback);
    s_battery_listening = true;
  } else {
    battery_state_service_unsubscribe();
    s_battery_listening = false;
    s_battery_dirty = false;
  }
}

bool complications_take_battery_dirty(void) {
  bool dirty = s_battery_dirty;
  s_battery_dirty = false;
  return dirty;
}

void complications_init(void) {
  s_battery_state_valid = false;
  s_battery_listening = false;
  s_battery_dirty = false;
}

void complications_deinit(void) {
  if (s_battery_listening) {
    battery_state_service_unsubscribe();
    s_battery_listening = false;
  }
}

bool complication_is_health(uint8_t type) {
  return type == COMP_STEPS || type == COMP_DISTANCE ||
         type == COMP_CALORIES || type == COMP_ACTIVE_MIN;
}

bool complication_is_time_based(uint8_t type) {
  return type == COMP_SUN || type == COMP_ALARM;
}

static void step_text(char *buffer, size_t size) {
  int steps = (int)health_service_sum_today(HealthMetricStepCount);
  if (steps >= 1000) {
    int whole = steps / 1000;
    int tenth = (steps % 1000) / 100;
    snprintf(buffer, size, "STEP %d.%dK", whole, tenth);
  } else {
    snprintf(buffer, size, "STEP %d", steps);
  }
}

static void distance_text(char *buffer, size_t size) {
  int meters = (int)health_service_sum_today(HealthMetricWalkedDistanceMeters);
  if (!settings_uses_miles()) {
    if (meters >= 10000) {
      snprintf(buffer, size, "DIS %dKM", meters / 1000);
    } else {
      snprintf(buffer, size, "DIS %d.%dKM", meters / 1000,
               (meters % 1000) / 100);
    }
  } else {
    int tenths = (meters * 10 + 804) / 1609;
    if (tenths >= 100) {
      snprintf(buffer, size, "DIS %dMI", (tenths + 5) / 10);
    } else {
      snprintf(buffer, size, "DIS %d.%dMI", tenths / 10, tenths % 10);
    }
  }
}

void complication_build_text(uint8_t type, char *buffer, size_t size,
                             struct tm *now) {
  if (!buffer || size == 0) {
    return;
  }
  buffer[0] = '\0';

  switch (type) {
    case COMP_BATTERY: {
      BatteryChargeState state = s_battery_state_valid
                                     ? s_battery_state
                                     : battery_state_service_peek();
      snprintf(buffer, size, "%s %d%%",
               state.is_charging ? "CHG" : "BAT", state.charge_percent);
      break;
    }
    case COMP_STEPS:
      step_text(buffer, size);
      break;
    case COMP_WEATHER_HL:
      if (g_weather.valid) {
        snprintf(buffer, size, "H%d L%d %d%%", weather_high(),
                 weather_low(), (int)g_weather.precip);
      } else {
        snprintf(buffer, size, "H-- L-- --%%");
      }
      break;
    case COMP_WIND: {
      char dir[4];
      char speed[12];
      weather_format_wind_direction(dir, sizeof(dir));
      weather_format_wind(speed, sizeof(speed));
      snprintf(buffer, size, "%s %s", dir, speed);
      break;
    }
    case COMP_SUN:
      weather_format_sun(buffer, size, now);
      break;
    case COMP_DATE: {
      int wday = now->tm_wday;
      if (wday < 0 || wday > 6) {
        wday = 0;
      }
      snprintf(buffer, size, "%s %d", k_day_names[wday], now->tm_mday);
      break;
    }
    case COMP_DAY: {
      int wday = now->tm_wday;
      if (wday < 0 || wday > 6) {
        wday = 0;
      }
      snprintf(buffer, size, "%s", k_day_names[wday]);
      break;
    }
    case COMP_MONTH: {
      int month = now->tm_mon;
      if (month < 0 || month > 11) {
        month = 0;
      }
      snprintf(buffer, size, "%s", k_month_names[month]);
      break;
    }
    case COMP_TIME: {
      int hour = now->tm_hour % 24;
      if (clock_is_24h_style()) {
        snprintf(buffer, size, "%02d:%02d", hour, now->tm_min);
      } else {
        int h = hour % 12;
        if (h == 0) {
          h = 12;
        }
        snprintf(buffer, size, "%d:%02d", h, now->tm_min);
      }
      break;
    }
    case COMP_TEMP:
      if (g_weather.valid) {
        weather_format_temp(buffer, size, g_weather.temp_c);
      } else {
        snprintf(buffer, size, "--^C");
      }
      break;
    case COMP_WEATHER:
      if (g_weather.valid) {
        char temp[12];
        weather_format_temp(temp, sizeof(temp), g_weather.temp_c);
        snprintf(buffer, size, "%s %s", weather_condition_text(), temp);
      } else {
        snprintf(buffer, size, "--");
      }
      break;
    case COMP_CONDITION:
      snprintf(buffer, size, "%s", weather_condition_text());
      break;
    case COMP_FEELS:
      weather_format_feels(buffer, size);
      break;
    case COMP_UV:
      if (g_weather.valid && g_weather.uv >= 0) {
        snprintf(buffer, size, "UV %d", (int)g_weather.uv);
      } else {
        snprintf(buffer, size, "UV --");
      }
      break;
    case COMP_HUMIDITY:
      if (g_weather.valid && g_weather.humidity >= 0) {
        snprintf(buffer, size, "HUM %d%%", (int)g_weather.humidity);
      } else {
        snprintf(buffer, size, "HUM --");
      }
      break;
    case COMP_PHONE_BATTERY: {
      int battery = phone_battery();
      if (battery < 0) {
        snprintf(buffer, size, "PHN --");
      } else {
        snprintf(buffer, size, "PHN %d%%", battery);
      }
      break;
    }
    case COMP_ALARM: {
      time_t next;
      if (!alarm_service_peek_next(&next)) {
        snprintf(buffer, size, "ALM --");
        break;
      }
      struct tm *alarm = localtime(&next);
      if (!alarm) {
        snprintf(buffer, size, "ALM --");
        break;
      }
      char time[12];
      if (clock_is_24h_style()) {
        snprintf(time, sizeof(time), "%02d:%02d", alarm->tm_hour,
                 alarm->tm_min);
      } else {
        char suffix = alarm->tm_hour < 12 ? 'A' : 'P';
        int h12 = alarm->tm_hour % 12;
        if (h12 == 0) {
          h12 = 12;
        }
        snprintf(time, sizeof(time), "%d:%02d%c", h12, alarm->tm_min,
                 suffix);
      }
      snprintf(buffer, size, "ALM %s", time);
      break;
    }
    case COMP_DISTANCE:
      distance_text(buffer, size);
      break;
    case COMP_CALORIES:
      snprintf(buffer, size, "CAL %d",
               (int)health_service_sum_today(HealthMetricActiveKCalories));
      break;
    case COMP_ACTIVE_MIN:
      snprintf(buffer, size, "ACT %dM",
               (int)(health_service_sum_today(HealthMetricActiveSeconds) / 60));
      break;
    case COMP_WEEK: {
      char week[8];
      if (strftime(week, sizeof(week), "%W", now) == 0) {
        snprintf(week, sizeof(week), "--");
      }
      snprintf(buffer, size, "WK %s", week);
      break;
    }
    case COMP_EMPTY:
    default:
      break;
  }
}


void complication_build_date_block(uint8_t format, char *buffer, size_t size,
                                   struct tm *now) {
  if (!buffer || size == 0) {
    return;
  }
  buffer[0] = '\0';
  if (!now || format == DATE_BLOCK_OFF) {
    return;
  }

  if (format == DATE_BLOCK_MONTH_YEAR) {
    int month = now->tm_mon;
    if (month < 0 || month > 11) {
      month = 0;
    }
    int year = (now->tm_year + 1900) % 100;
    if (year < 0) {
      year += 100;
    }
    snprintf(buffer, size, "%s %02d", k_month_short_names[month], year);
    return;
  }

  int wday = now->tm_wday;
  if (wday < 0 || wday > 6) {
    wday = 0;
  }
  snprintf(buffer, size, "%s %d", k_day_names[wday], now->tm_mday);
}
