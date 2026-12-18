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

// Pebble redraws the whole window whenever any layer is marked dirty, so a
// single layer draws the face. The mostly-static content is cached in an
// 8-bit bitmap and only rebuilt when that content actually changes; normal
// minute ticks just blit the cache and redraw the minute digits.
static Layer *s_face_layer;
static GBitmap *s_static_cache;
static bool s_static_cache_valid;

static char s_cache_above[40];
static char s_cache_below[40];
static char s_cache_bezel[SLOT_COUNT][40];
static bool s_cache_valid;
// Asynchronous updates only flag work for the next minute tick. This keeps
// redraws to at most one per minute, plus immediate repaints for settings.
static bool s_pending_refresh;
static bool s_pending_connection_refresh;

// Health metrics are comparatively expensive to query. They change slowly
// enough to refresh on a slower cadence than the minute display; the value is
// still redrawn only on the minute tick.
#define HEALTH_REFRESH_MINUTES 5
static uint8_t s_health_minutes_left;

static void send_subscription_state(void);

static void prv_update_time(void) {
  time_t now = time(NULL);
  struct tm *t = localtime(&now);
  if (t) {
    s_now = *t;
  }
}

static void mark_static(void) {
  s_static_cache_valid = false;
  if (s_face_layer) {
    layer_mark_dirty(s_face_layer);
  }
}

static void mark_minutes(void) {
  if (s_face_layer) {
    layer_mark_dirty(s_face_layer);
  }
}

static void build_complication_text(uint8_t type, char *buf, size_t size) {
  buf[0] = '\0';
  if (type == COMP_EMPTY) return;
  complication_build_text(type, buf, size, &s_now);
}

static void build_slot_text(int slot, char *buf, size_t size) {
  buf[0] = '\0';
  if (slot < 0 || slot >= SLOT_COUNT) return;
  build_complication_text(g_settings.slots[slot], buf, size);
}

static bool update_cached_text(uint8_t type, char *cache, size_t size,
                               bool refresh_health, bool force_all) {
  if (!refresh_health && complication_is_health(type)) {
    return false;
  }
  if (!force_all && !complication_is_time_based(type) &&
      !complication_is_health(type)) {
    return false;
  }
  char text[40];
  build_complication_text(type, text, sizeof(text));
  if (strcmp(text, cache) == 0) {
    return false;
  }
  strcpy(cache, text);
  return true;
}

static bool visible_uses_health(void) {
  if (s_quiet) {
    return complication_is_health(g_settings.quiet_top) ||
           complication_is_health(g_settings.quiet_above);
  }
  for (int i = 0; i < SLOT_COUNT; i++) {
    if (i == 1 && g_settings.style == WATCH_STYLE_BIG_HOUR) continue;
    if (complication_is_health(g_settings.slots[i])) {
      return true;
    }
  }
  return complication_is_health(g_settings.above) ||
         complication_is_health(g_settings.below);
}

// Rebuild the cached strings and report whether the static content needs a
// repaint. The caller decides when to actually schedule that repaint.
static bool update_dynamic_layers(bool force_all) {
  if (!s_cache_valid) {
    if (s_quiet) {
      build_complication_text(g_settings.quiet_top, s_cache_bezel[0],
                              sizeof(s_cache_bezel[0]));
      build_complication_text(g_settings.quiet_above, s_cache_above,
                              sizeof(s_cache_above));
    } else {
      for (int i = 0; i < SLOT_COUNT; i++) {
        if (i == 1 && g_settings.style == WATCH_STYLE_BIG_HOUR) continue;
        build_slot_text(i, s_cache_bezel[i], sizeof(s_cache_bezel[i]));
      }
      build_complication_text(g_settings.above, s_cache_above,
                              sizeof(s_cache_above));
      build_complication_text(g_settings.below, s_cache_below,
                              sizeof(s_cache_below));
    }
    s_cache_valid = true;
    s_health_minutes_left = HEALTH_REFRESH_MINUTES - 1;
    return true;
  }

  bool refresh_health = false;
  if (visible_uses_health()) {
    if (s_health_minutes_left == 0) {
      refresh_health = true;
      s_health_minutes_left = HEALTH_REFRESH_MINUTES - 1;
    } else {
      s_health_minutes_left--;
    }
  }

  bool changed = false;
  if (s_quiet) {
    if (update_cached_text(g_settings.quiet_top, s_cache_bezel[0],
                           sizeof(s_cache_bezel[0]), refresh_health,
                           force_all)) {
      changed = true;
    }
    if (update_cached_text(g_settings.quiet_above, s_cache_above,
                           sizeof(s_cache_above), refresh_health,
                           force_all)) {
      changed = true;
    }
    return changed;
  }

  for (int i = 0; i < SLOT_COUNT; i++) {
    if (i == 1 && g_settings.style == WATCH_STYLE_BIG_HOUR) continue;
    uint8_t type = g_settings.slots[i];
    if (!refresh_health && complication_is_health(type)) {
      continue;
    }
    if (!force_all && !complication_is_time_based(type) &&
        !complication_is_health(type)) {
      continue;
    }
    char text[40];
    build_slot_text(i, text, sizeof(text));
    if (strcmp(text, s_cache_bezel[i]) != 0) {
      strcpy(s_cache_bezel[i], text);
      changed = true;
    }
  }

  if (update_cached_text(g_settings.above, s_cache_above,
                         sizeof(s_cache_above), refresh_health, force_all)) {
    changed = true;
  }
  if (update_cached_text(g_settings.below, s_cache_below,
                         sizeof(s_cache_below), refresh_health, force_all)) {
    changed = true;
  }

  return changed;
}

static void cache_static_frame(Layer *layer, GContext *ctx) {
  if (!s_static_cache) {
    return;
  }
  Layer *root = window_get_root_layer(layer_get_window(layer));
  GRect root_frame = layer_get_frame(root);
  // Only capture when the window is fully settled; during transitions the
  // root layer origin can be off-screen.
  if (root_frame.origin.x != 0 || root_frame.origin.y != 0) {
    return;
  }
  GBitmap *fb = graphics_capture_frame_buffer(ctx);
  if (!fb) {
    return;
  }
  GRect fb_bounds = gbitmap_get_bounds(fb);
  GRect cache_bounds = gbitmap_get_bounds(s_static_cache);
  int w = cache_bounds.size.w;
  int h = cache_bounds.size.h;
  if (fb_bounds.size.w < w || fb_bounds.size.h < h) {
    graphics_release_frame_buffer(ctx, fb);
    return;
  }
  uint8_t *dst = gbitmap_get_data(s_static_cache);
  int dst_row = gbitmap_get_bytes_per_row(s_static_cache);
  // Gabbro's framebuffer is circular (8BitCircular) with per-row valid x
  // ranges. Start from an opaque black rectangle and copy the valid pixels.
  GColor black = GColorBlack;
  for (int y = 0; y < h; y++) {
    memset(dst + y * dst_row, black.argb, dst_row);
  }
  if (gbitmap_get_format(fb) == GBitmapFormat8BitCircular) {
    for (int y = 0; y < h; y++) {
      GBitmapDataRowInfo info = gbitmap_get_data_row_info(fb, (uint16_t)y);
      int x0 = info.min_x < 0 ? 0 : info.min_x;
      int x1 = info.max_x >= w ? w - 1 : info.max_x;
      if (x0 <= x1) {
        memcpy(dst + y * dst_row + x0, info.data + x0, x1 - x0 + 1);
      }
    }
  } else {
    const uint8_t *src = gbitmap_get_data(fb);
    int src_row = gbitmap_get_bytes_per_row(fb);
    int copy_w = src_row < w ? src_row : w;
    for (int y = 0; y < h; y++) {
      memcpy(dst + y * dst_row, src + y * src_row, copy_w);
    }
  }
  graphics_release_frame_buffer(ctx, fb);
  s_static_cache_valid = true;
}

static void face_update_proc(Layer *layer, GContext *ctx) {
  if (s_static_cache_valid && s_static_cache) {
    graphics_draw_bitmap_in_rect(
        ctx, s_static_cache,
        GRect(0, 0, layer_get_bounds(layer).size.w,
              layer_get_bounds(layer).size.h));
  } else {
    face_draw_static(ctx, &s_now, s_quiet);
    cache_static_frame(layer, ctx);
  }
  face_draw_minutes(ctx, &s_now, GPoint(0, 0));
}

static void redraw_all(void) {
  s_static_cache_valid = false;
  if (s_face_layer) {
    layer_mark_dirty(s_face_layer);
  }
}

static bool refresh_quiet(void) {
  bool quiet = quiet_time_is_active();
  if (quiet == s_quiet) {
    return false;
  }
  s_quiet = quiet;
  s_cache_valid = false;
  complications_update_battery_listener(s_quiet);
  return true;
}

static void tick_handler(struct tm *tick_time, TimeUnits units_changed) {
  bool hour_changed = tick_time->tm_hour != s_now.tm_hour;
  bool date_changed = tick_time->tm_mday != s_now.tm_mday ||
                      tick_time->tm_wday != s_now.tm_wday;
  s_now = *tick_time;

  bool quiet_changed = refresh_quiet();
  bool pending_refresh = s_pending_refresh;
  bool pending_connection = s_pending_connection_refresh;
  s_pending_refresh = false;
  s_pending_connection_refresh = false;
  bool battery_changed = complications_take_battery_dirty();
  bool force_all = hour_changed || date_changed || pending_refresh ||
                   battery_changed;
  bool dynamic_changed = update_dynamic_layers(force_all);

  // Minutes are redrawn every minute. The static layer is also only repainted
  // here, once per minute at most, when something visible changed.
  mark_minutes();
  if (hour_changed || date_changed || quiet_changed ||
      dynamic_changed || pending_refresh || pending_connection) {
    mark_static();
  }
  if (quiet_changed) {
    send_subscription_state();
  }
}

static void focus_handler(bool in_focus) {
  if (in_focus) {
    // Do not repaint for focus changes; the next minute tick picks up any
    // change in Quiet Time state, hour/date, or pending data. s_now is left
    // alone so the next tick still detects an hour/date change that happened
    // while the face was unfocused.
    if (refresh_quiet()) {
      s_pending_refresh = true;
      send_subscription_state();
    }
  }
}

static void connection_handler(bool connected) {
  (void)connected;
  // Defer the redraw to the next minute tick.
  s_pending_connection_refresh = true;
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
  dict_write_int32(iter, MESSAGE_KEY_Style, g_settings.style);
  dict_write_int32(iter, MESSAGE_KEY_QuietSlot12, g_settings.quiet_top);
  dict_write_int32(iter, MESSAGE_KEY_QuietSlotAbove, g_settings.quiet_above);
  dict_write_int32(iter, MESSAGE_KEY_ConfigVersion, 8);
  app_message_outbox_send();
}

static bool needs_equal(ComplicationNeeds a, ComplicationNeeds b) {
  return a.weather == b.weather && a.units == b.units &&
         a.phone == b.phone && a.battery == b.battery;
}

static void send_subscription_state(void) {
  DictionaryIterator *iter;
  if (app_message_outbox_begin(&iter) != APP_MSG_OK) {
    return;
  }
  ComplicationNeeds needs = complications_get_needs(s_quiet);
  dict_write_int32(iter, MESSAGE_KEY_NeedWeather, needs.weather ? 1 : 0);
  dict_write_int32(iter, MESSAGE_KEY_NeedUnits, needs.units ? 1 : 0);
  dict_write_int32(iter, MESSAGE_KEY_NeedPhone, needs.phone ? 1 : 0);
  if (needs.weather || needs.units || needs.phone) {
    dict_write_int32(iter, MESSAGE_KEY_WeatherRequest, 1);
  }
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
      uint8_t value = t->value->int32 != 0;
      if (g_settings.temp_f != value) {
        g_settings.temp_f = value;
        changed = true;
      }
    } else if (t->key == MESSAGE_KEY_UnitsDistance) {
      uint8_t value = t->value->int32 != 0;
      if (g_settings.distance_mi != value) {
        g_settings.distance_mi = value;
        changed = true;
      }
    } else if (t->key == MESSAGE_KEY_UnitsWind) {
      uint8_t value = t->value->int32;
      if (g_settings.wind_unit != value) {
        g_settings.wind_unit = value;
        changed = true;
      }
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
    } else if (t->key == MESSAGE_KEY_QuietSlot12) {
      g_settings.quiet_top = t->value->int32;
      changed = true;
    } else if (t->key == MESSAGE_KEY_QuietSlotAbove) {
      g_settings.quiet_above = t->value->int32;
      changed = true;
    } else if (t->key == MESSAGE_KEY_Style) {
      g_settings.style = t->value->int32;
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
    settings_save();
  }
  return changed;
}

static void inbox_received(DictionaryIterator *iter, void *context) {
  ComplicationNeeds old_needs = complications_get_needs(s_quiet);
  bool quiet_changed = refresh_quiet();
  bool weather_changed = weather_handle_message(iter);
  bool phone_changed = phone_handle_message(iter);
  bool settings_changed = apply_settings_message(iter);

  bool wants_config = false;
  bool wants_subscription_state = false;
  Tuple *t = dict_read_first(iter);
  while (t) {
    if (t->key == MESSAGE_KEY_ConfigRequest) {
      wants_config = true;
    } else if (t->key == MESSAGE_KEY_SubscriptionRequest) {
      wants_subscription_state = true;
    }
    t = dict_read_next(iter);
  }

  if (wants_config) {
    send_config_snapshot();
  }
  if (settings_changed) {
    // User settings changes are the one immediate repaint path.
    s_cache_valid = false;
    s_pending_refresh = false;
    s_pending_connection_refresh = false;
    complications_update_battery_listener(s_quiet);
    update_dynamic_layers(true);
    redraw_all();
  } else {
    ComplicationNeeds visible_needs = complications_get_needs(s_quiet);
    bool visible_data_changed =
        (weather_changed && visible_needs.weather) ||
        (phone_changed && visible_needs.phone);
    if (quiet_changed || visible_data_changed) {
      // Defer Quiet Time and visible data changes to the next tick.
      if (quiet_changed) {
        s_cache_valid = false;
      }
      s_pending_refresh = true;
    }
  }
  ComplicationNeeds new_needs = complications_get_needs(s_quiet);
  if (wants_subscription_state || !needs_equal(old_needs, new_needs)) {
    send_subscription_state();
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

  s_face_layer = layer_create(bounds);
  layer_set_update_proc(s_face_layer, face_update_proc);
  layer_add_child(root, s_face_layer);

  s_static_cache = gbitmap_create_blank(GSize(bounds.size.w, bounds.size.h),
                                        GBitmapFormat8Bit);
  s_static_cache_valid = false;

  s_quiet = quiet_time_is_active();
  s_cache_valid = false;
  s_pending_refresh = false;
  s_pending_connection_refresh = false;
  complications_update_battery_listener(s_quiet);
  update_dynamic_layers(true);
  redraw_all();
}

static void window_unload(Window *window) {
  if (s_face_layer) {
    layer_destroy(s_face_layer);
    s_face_layer = NULL;
  }
  if (s_static_cache) {
    gbitmap_destroy(s_static_cache);
    s_static_cache = NULL;
  }
  s_static_cache_valid = false;
}

static void init(void) {
  settings_load();
  weather_load();
  phone_load();
  complications_init();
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

  send_subscription_state();
}

static void deinit(void) {
  tick_timer_service_unsubscribe();
  app_focus_service_unsubscribe();
  connection_service_unsubscribe();
  complications_deinit();
  font_deinit();
  window_destroy(s_window);
}

int main(void) {
  init();
  app_event_loop();
  deinit();
}
