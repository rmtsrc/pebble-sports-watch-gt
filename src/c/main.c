#include <pebble.h>

#include <string.h>

#include "complications.h"
#include "face.h"
#include "font.h"
#include "phone.h"
#include "settings.h"
#include "weather.h"

static Window *s_window;
static struct tm s_now;
static bool s_quiet;

// The static layer holds everything that changes at most once an hour (or on
// a data update). The minutes layer is the only thing redrawn every minute.
static Layer *s_static_layer;
static Layer *s_minutes_layer;

static char s_cache_above[40];
static char s_cache_below[40];
static char s_cache_bezel[SLOT_COUNT][40];
static bool s_cache_valid;

static void prv_update_time(void) {
  time_t now = time(NULL);
  struct tm *t = localtime(&now);
  if (t) {
    s_now = *t;
  }
}

static void mark_static(void) {
  if (s_static_layer) {
    layer_mark_dirty(s_static_layer);
  }
}

static void mark_minutes(void) {
  if (s_minutes_layer) {
    layer_mark_dirty(s_minutes_layer);
  }
}

static void build_slot_text(int slot, char *buf, size_t size) {
  buf[0] = '\0';
  if (slot < 0 || slot >= SLOT_COUNT) return;
  uint8_t type = g_settings.slots[slot];
  if (type == COMP_EMPTY) return;
  complication_build_text(type, buf, size, &s_now);
}

static void build_center_text(uint8_t type, char *buf, size_t size) {
  buf[0] = '\0';
  if (type == COMP_EMPTY) return;
  complication_build_text(type, buf, size, &s_now);
}

// Rebuild the cached strings and only dirty the static layer when something
// visible actually changed. This avoids a full repaint on every data message.
static void update_dynamic_layers(void) {
  // While Quiet Time hides the complications there is no reason to query the
  // battery or health services, build strings, or repaint the static layer.
  if (s_quiet) {
    s_cache_valid = false;
    return;
  }
  if (!s_cache_valid) {
    for (int i = 0; i < SLOT_COUNT; i++) {
      if (i == 1) continue;
      build_slot_text(i, s_cache_bezel[i], sizeof(s_cache_bezel[i]));
    }
    build_center_text(g_settings.above, s_cache_above,
                      sizeof(s_cache_above));
    build_center_text(g_settings.below, s_cache_below,
                      sizeof(s_cache_below));
    s_cache_valid = true;
    mark_static();
    return;
  }

  bool changed = false;
  for (int i = 0; i < SLOT_COUNT; i++) {
    if (i == 1) continue;
    char text[40];
    build_slot_text(i, text, sizeof(text));
    if (strcmp(text, s_cache_bezel[i]) != 0) {
      strcpy(s_cache_bezel[i], text);
      changed = true;
    }
  }

  char text[40];
  build_center_text(g_settings.above, text, sizeof(text));
  if (strcmp(text, s_cache_above) != 0) {
    strcpy(s_cache_above, text);
    changed = true;
  }

  build_center_text(g_settings.below, text, sizeof(text));
  if (strcmp(text, s_cache_below) != 0) {
    strcpy(s_cache_below, text);
    changed = true;
  }

  if (changed) {
    mark_static();
  }
}

static void static_update_proc(Layer *layer, GContext *ctx) {
  face_draw_static(ctx, &s_now, s_quiet);
}

static void minutes_update_proc(Layer *layer, GContext *ctx) {
  face_draw_minutes(ctx, &s_now, layer_get_frame(layer).origin);
}

static void redraw_all(void) {
  mark_static();
  mark_minutes();
}

static void refresh_quiet(void) {
  bool quiet = quiet_time_is_active();
  if (quiet == s_quiet) {
    return;
  }
  s_quiet = quiet;
  s_cache_valid = false;
  mark_static();
}

static void tick_handler(struct tm *tick_time, TimeUnits units_changed) {
  bool hour_changed = tick_time->tm_hour != s_now.tm_hour;
  bool date_changed = tick_time->tm_mday != s_now.tm_mday ||
                      tick_time->tm_wday != s_now.tm_wday;
  s_now = *tick_time;

  refresh_quiet();

  // Minutes are redrawn every minute. The static layer only needs a repaint
  // when the hour or date changes, or when a visible complication changes.
  mark_minutes();
  update_dynamic_layers();
  if (hour_changed || date_changed) {
    mark_static();
  }
}

static void focus_handler(bool in_focus) {
  if (in_focus) {
    prv_update_time();
    refresh_quiet();
    s_cache_valid = false;
    update_dynamic_layers();
    redraw_all();
  }
}

static void connection_handler(bool connected) {
  (void)connected;
  mark_static();
}

static void send_config_snapshot(void) {
  DictionaryIterator *iter;
  if (app_message_outbox_begin(&iter) != APP_MSG_OK) {
    return;
  }
  dict_write_int32(iter, MESSAGE_KEY_Slot12, g_settings.slots[0]);
  dict_write_int32(iter, MESSAGE_KEY_Slot2, g_settings.slots[1]);
  dict_write_int32(iter, MESSAGE_KEY_Slot4, g_settings.slots[2]);
  dict_write_int32(iter, MESSAGE_KEY_Slot6, g_settings.slots[3]);
  dict_write_int32(iter, MESSAGE_KEY_Slot8, g_settings.slots[4]);
  dict_write_int32(iter, MESSAGE_KEY_Slot10, g_settings.slots[5]);
  dict_write_int32(iter, MESSAGE_KEY_ShowRing, g_settings.show_ring ? 1 : 0);
  dict_write_int32(iter, MESSAGE_KEY_HatchHours, g_settings.hatch_hours ? 1 : 0);
  dict_write_int32(iter, MESSAGE_KEY_SlotAbove, g_settings.above);
  dict_write_int32(iter, MESSAGE_KEY_SlotBelow, g_settings.below);
  dict_write_int32(iter, MESSAGE_KEY_TextColor, g_settings.text_color);
  dict_write_int32(iter, MESSAGE_KEY_AccentColor, g_settings.accent_color);
  dict_write_int32(iter, MESSAGE_KEY_WeatherIconColor, g_settings.icon_color);
  dict_write_int32(iter, MESSAGE_KEY_DateBlock, g_settings.date_block);
  dict_write_int32(iter, MESSAGE_KEY_ConfigVersion, 6);
  app_message_outbox_send();
}

static void request_weather(void) {
  DictionaryIterator *iter;
  if (app_message_outbox_begin(&iter) != APP_MSG_OK) {
    return;
  }
  dict_write_int32(iter, MESSAGE_KEY_WeatherRequest, 1);
  app_message_outbox_send();
}

static bool apply_settings_message(DictionaryIterator *iter) {
  bool changed = false;
  Tuple *t = dict_read_first(iter);
  while (t) {
    if (t->key == MESSAGE_KEY_Slot12) {
      g_settings.slots[0] = t->value->int32;
      changed = true;
    } else if (t->key == MESSAGE_KEY_Slot2) {
      g_settings.slots[1] = t->value->int32;
      changed = true;
    } else if (t->key == MESSAGE_KEY_Slot4) {
      g_settings.slots[2] = t->value->int32;
      changed = true;
    } else if (t->key == MESSAGE_KEY_Slot6) {
      g_settings.slots[3] = t->value->int32;
      changed = true;
    } else if (t->key == MESSAGE_KEY_Slot8) {
      g_settings.slots[4] = t->value->int32;
      changed = true;
    } else if (t->key == MESSAGE_KEY_Slot10) {
      g_settings.slots[5] = t->value->int32;
      changed = true;
    } else if (t->key == MESSAGE_KEY_UnitsTemp) {
      g_settings.temp_f = t->value->int32 != 0;
      changed = true;
    } else if (t->key == MESSAGE_KEY_UnitsDistance) {
      g_settings.distance_mi = t->value->int32 != 0;
      changed = true;
    } else if (t->key == MESSAGE_KEY_UnitsWind) {
      g_settings.wind_unit = t->value->int32;
      changed = true;
    } else if (t->key == MESSAGE_KEY_ShowRing) {
      g_settings.show_ring = t->value->int32 != 0;
      changed = true;
    } else if (t->key == MESSAGE_KEY_HatchHours) {
      g_settings.hatch_hours = t->value->int32 != 0;
      changed = true;
    } else if (t->key == MESSAGE_KEY_SlotAbove) {
      g_settings.above = t->value->int32;
      changed = true;
    } else if (t->key == MESSAGE_KEY_SlotBelow) {
      g_settings.below = t->value->int32;
      changed = true;
    } else if (t->key == MESSAGE_KEY_TextColor) {
      g_settings.text_color = t->value->int32;
      changed = true;
    } else if (t->key == MESSAGE_KEY_AccentColor) {
      g_settings.accent_color = t->value->int32;
      changed = true;
    } else if (t->key == MESSAGE_KEY_WeatherIconColor) {
      g_settings.icon_color = t->value->int32;
      changed = true;
    } else if (t->key == MESSAGE_KEY_DateBlock) {
      g_settings.date_block = t->value->int32;
      changed = true;
    }
    t = dict_read_next(iter);
  }
  if (changed) {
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
    settings_save();
  }
  return changed;
}

static void inbox_received(DictionaryIterator *iter, void *context) {
  refresh_quiet();
  bool weather_changed = weather_handle_message(iter);
  bool phone_changed = phone_handle_message(iter);
  bool settings_changed = apply_settings_message(iter);

  bool wants_config = false;
  bool wants_weather = false;
  Tuple *t = dict_read_first(iter);
  while (t) {
    if (t->key == MESSAGE_KEY_ConfigRequest) {
      wants_config = true;
    } else if (t->key == MESSAGE_KEY_WeatherRequest) {
      wants_weather = true;
    }
    t = dict_read_next(iter);
  }

  if (wants_config) {
    send_config_snapshot();
  }
  if (wants_weather) {
    request_weather();
  }
  if (settings_changed) {
    s_cache_valid = false;
    update_dynamic_layers();
    redraw_all();
  } else if (weather_changed || phone_changed) {
    s_cache_valid = false;
    update_dynamic_layers();
  }
}

static void inbox_dropped(AppMessageResult reason, void *context) {
  APP_LOG(APP_LOG_LEVEL_WARNING, "inbox dropped: %d", (int)reason);
}

static void outbox_failed(DictionaryIterator *iter, AppMessageResult reason,
                          void *context) {
  APP_LOG(APP_LOG_LEVEL_WARNING, "outbox failed: %d", (int)reason);
}

static void window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  GRect bounds = layer_get_bounds(root);

  s_static_layer = layer_create(bounds);
  layer_set_update_proc(s_static_layer, static_update_proc);
  layer_add_child(root, s_static_layer);

  // Only the minute digits live on their own layer. Keeping this frame tight
  // means each minute tick repaints a small area instead of the whole face.
  s_minutes_layer = layer_create(GRect(180, 60, 64, 62));
  layer_set_update_proc(s_minutes_layer, minutes_update_proc);
  layer_add_child(root, s_minutes_layer);

  s_quiet = quiet_time_is_active();
  s_cache_valid = false;
  update_dynamic_layers();
  redraw_all();
}

static void window_unload(Window *window) {
  if (s_minutes_layer) {
    layer_destroy(s_minutes_layer);
    s_minutes_layer = NULL;
  }
  if (s_static_layer) {
    layer_destroy(s_static_layer);
    s_static_layer = NULL;
  }
}

static void init(void) {
  settings_load();
  weather_load();
  phone_load();
  font_init();
  prv_update_time();

  s_window = window_create();
  window_set_background_color(s_window, GColorBlack);
  window_set_window_handlers(s_window, (WindowHandlers){
                                          .load = window_load,
                                          .unload = window_unload,
                                      });
  window_stack_push(s_window, true);

  tick_timer_service_subscribe(MINUTE_UNIT, tick_handler);
  app_focus_service_subscribe_handlers((AppFocusHandlers){
      .did_focus = focus_handler,
  });
  connection_service_subscribe((ConnectionHandlers){
      .pebble_app_connection_handler = connection_handler,
  });

  app_message_register_inbox_received(inbox_received);
  app_message_register_inbox_dropped(inbox_dropped);
  app_message_register_outbox_failed(outbox_failed);
  app_message_open(512, 512);

  request_weather();
}

static void deinit(void) {
  tick_timer_service_unsubscribe();
  app_focus_service_unsubscribe();
  connection_service_unsubscribe();
  font_deinit();
  window_destroy(s_window);
}

int main(void) {
  init();
  app_event_loop();
  deinit();
}
