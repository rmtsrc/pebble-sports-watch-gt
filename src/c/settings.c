#include "settings.h"

#include <string.h>

Settings g_settings;

static const uint8_t k_default_slots[SLOT_COUNT] = {
    COMP_BATTERY,      // 12
    COMP_DATE,         // 2 (Digital style only)
    COMP_STEPS,        // 4
    COMP_WEATHER_HL,   // 6
    COMP_WIND,         // 8
    COMP_SUN           // 10
};

static void settings_reset(void) {
  memset(&g_settings, 0, sizeof(g_settings));
  g_settings.version = SETTINGS_VERSION;
  g_settings.show_ring = true;
  g_settings.hatch_hours = true;
  g_settings.above = COMP_EMPTY;
  g_settings.below = COMP_WEATHER;
  g_settings.quiet_top = COMP_BATTERY;
  g_settings.quiet_above = COMP_EMPTY;
  g_settings.text_color = COLOR_WHITE;
  g_settings.accent_color = COLOR_RED;
  g_settings.icon_color = COLOR_YELLOW;
  g_settings.date_block = DATE_BLOCK_DAY;
  g_settings.style = WATCH_STYLE_BIG_HOUR;
  memcpy(g_settings.slots, k_default_slots, sizeof(k_default_slots));
}

static void settings_validate(void) {
  for (int i = 0; i < SLOT_COUNT; i++) {
    if (g_settings.slots[i] >= COMP_COUNT) {
      g_settings.slots[i] = COMP_EMPTY;
    }
  }
  if (g_settings.above >= COMP_COUNT) {
    g_settings.above = COMP_EMPTY;
  }
  if (g_settings.below >= COMP_COUNT) {
    g_settings.below = COMP_WEATHER;
  }
  if (g_settings.quiet_top >= COMP_COUNT) {
    g_settings.quiet_top = COMP_BATTERY;
  }
  if (g_settings.quiet_above >= COMP_COUNT) {
    g_settings.quiet_above = COMP_EMPTY;
  }
  if (g_settings.temp_f > 1) {
    g_settings.temp_f = 0;
  }
  if (g_settings.distance_mi > 1) {
    g_settings.distance_mi = 0;
  }
  if (g_settings.wind_unit >= 4) {
    g_settings.wind_unit = 0;
  }
  if (g_settings.text_color >= COLOR_COUNT) {
    g_settings.text_color = COLOR_WHITE;
  }
  if (g_settings.accent_color >= COLOR_COUNT) {
    g_settings.accent_color = COLOR_RED;
  }
  if (g_settings.icon_color >= COLOR_COUNT) {
    g_settings.icon_color = COLOR_YELLOW;
  }
  if (g_settings.date_block >= DATE_BLOCK_COUNT) {
    g_settings.date_block = DATE_BLOCK_DAY;
  }
  if (g_settings.style >= WATCH_STYLE_COUNT) {
    g_settings.style = WATCH_STYLE_BIG_HOUR;
  }
}

void settings_load(void) {
  settings_reset();
  if (persist_exists(SETTINGS_PERSIST_KEY)) {
    Settings stored;
    int size = persist_read_data(SETTINGS_PERSIST_KEY, &stored,
                                 sizeof(stored));
    if (size == (int)sizeof(stored) && stored.version == SETTINGS_VERSION) {
      g_settings = stored;
    }
  }
  settings_validate();
}

void settings_save(void) {
  persist_write_data(SETTINGS_PERSIST_KEY, &g_settings, sizeof(g_settings));
}

int settings_slot_angle(int slot) {
  static const int angles[SLOT_COUNT] = {0, 60, 120, 180, 240, 300};
  if (slot < 0 || slot >= SLOT_COUNT) {
    return 0;
  }
  return angles[slot];
}


static GColor color_for(uint8_t index, GColor fallback) {
  switch (index) {
    case COLOR_WHITE: return GColorWhite;
    case COLOR_RED: return GColorRed;
    case COLOR_YELLOW: return GColorYellow;
    case COLOR_ORANGE: return GColorOrange;
    case COLOR_GREEN: return GColorGreen;
    case COLOR_CYAN: return GColorCyan;
    case COLOR_BLUE: return GColorBlue;
    case COLOR_PURPLE: return GColorPurple;
    case COLOR_LIGHT_GRAY: return GColorLightGray;
    default: return fallback;
  }
}

GColor settings_text_color(void) {
  return color_for(g_settings.text_color, GColorWhite);
}

GColor settings_accent_color(void) {
  return color_for(g_settings.accent_color, GColorRed);
}

GColor settings_icon_color(void) {
  return color_for(g_settings.icon_color, GColorYellow);
}

bool settings_uses_fahrenheit(void) {
  return g_settings.temp_f != 0;
}

bool settings_uses_miles(void) {
  return g_settings.distance_mi != 0;
}

uint8_t settings_wind_unit(void) {
  return g_settings.wind_unit;
}
