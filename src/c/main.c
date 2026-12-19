#include <pebble.h>

#include <string.h>
#include <stdlib.h>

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
// single layer draws the face. The mostly-static content is cached as packed
// circular rows (only the valid framebuffer pixels) and only rebuilt when that
// content actually changes; normal minute ticks blit the cache and redraw the
// minute digits.
static Layer *s_face_layer;
#define STATIC_CACHE_MAX_ROWS 260
static uint8_t *s_static_cache;
static uint32_t s_static_cache_size;
static uint16_t s_cache_row_count;
static uint16_t s_cache_row_x[STATIC_CACHE_MAX_ROWS];
static uint16_t s_cache_row_len[STATIC_CACHE_MAX_ROWS];
static uint16_t s_cache_row_off[STATIC_CACHE_MAX_ROWS];
static uint8_t *s_cache_row_ptr[STATIC_CACHE_MAX_ROWS];
static uint8_t *s_cache_fb_ptr;
static int s_cache_fb_stride;
static bool s_cache_circular;
static bool s_static_cache_valid;
static bool s_hour_only_update;

static char s_cache_above[40];
static char s_cache_below[40];
static char s_cache_bezel[SLOT_COUNT][40];
static bool s_cache_valid;
// Asynchronous updates only flag work for the next minute tick. This keeps
// redraws to at most one per minute, plus immediate repaints for settings.
#define DIRTY_WEATHER (1u << 0)
#define DIRTY_PHONE (1u << 1)
#define DIRTY_BATTERY (1u << 2)
#define DIRTY_EVERYTHING (1u << 7)
static uint8_t s_pending_data_refresh;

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

static bool complication_should_refresh(uint8_t type, bool refresh_health,
                                        uint8_t dirty_mask) {
  if (complication_is_health(type)) {
    return refresh_health || (dirty_mask & DIRTY_EVERYTHING);
  }
  if (complication_is_time_based(type)) {
    return true;
  }
  if (dirty_mask & DIRTY_EVERYTHING) {
    return true;
  }
  if ((dirty_mask & DIRTY_WEATHER) && complication_uses_weather(type)) {
    return true;
  }
  if ((dirty_mask & DIRTY_PHONE) && type == COMP_PHONE_BATTERY) {
    return true;
  }
  if ((dirty_mask & DIRTY_BATTERY) && type == COMP_BATTERY) {
    return true;
  }
  return false;
}

static bool update_cached_text(uint8_t type, char *cache, size_t size,
                               bool refresh_health, uint8_t dirty_mask) {
  if (!complication_should_refresh(type, refresh_health, dirty_mask)) {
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
static bool update_dynamic_layers(uint8_t dirty_mask) {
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
                           dirty_mask)) {
      changed = true;
    }
    if (update_cached_text(g_settings.quiet_above, s_cache_above,
                           sizeof(s_cache_above), refresh_health,
                           dirty_mask)) {
      changed = true;
    }
    return changed;
  }

  for (int i = 0; i < SLOT_COUNT; i++) {
    if (i == 1 && g_settings.style == WATCH_STYLE_BIG_HOUR) continue;
    uint8_t type = g_settings.slots[i];
    if (!complication_should_refresh(type, refresh_health, dirty_mask)) {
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
                         sizeof(s_cache_above), refresh_health, dirty_mask)) {
    changed = true;
  }
  if (update_cached_text(g_settings.below, s_cache_below,
                         sizeof(s_cache_below), refresh_health, dirty_mask)) {
    changed = true;
  }

  return changed;
}

static bool alloc_static_cache(GBitmap *fb) {
  GRect fb_bounds = gbitmap_get_bounds(fb);
  int w = fb_bounds.size.w;
  int h = fb_bounds.size.h;
  if (w <= 0 || h <= 0 || h > STATIC_CACHE_MAX_ROWS) {
    return false;
  }
  bool circular = gbitmap_get_format(fb) == GBitmapFormat8BitCircular;
  s_cache_circular = circular;
  s_cache_fb_ptr = circular ? NULL : gbitmap_get_data(fb);
  s_cache_fb_stride = circular ? 0 : gbitmap_get_bytes_per_row(fb);
  uint32_t total = 0;
  s_cache_row_count = (uint16_t)h;
  for (int y = 0; y < h; y++) {
    uint16_t x0 = 0;
    uint16_t len = (uint16_t)w;
    s_cache_row_ptr[y] = NULL;
    if (circular) {
      GBitmapDataRowInfo info = gbitmap_get_data_row_info(fb, (uint16_t)y);
      s_cache_row_ptr[y] = info.data;
      int start = info.min_x < 0 ? 0 : info.min_x;
      int end = info.max_x >= w ? w - 1 : info.max_x;
      if (start <= end) {
        x0 = (uint16_t)start;
        len = (uint16_t)(end - start + 1);
      } else {
        x0 = 0;
        len = 0;
      }
    }
    s_cache_row_x[y] = x0;
    s_cache_row_len[y] = len;
    s_cache_row_off[y] = (uint16_t)total;
    total += len;
  }
  if (total > 65535u) {
    s_cache_row_count = 0;
    return false;
  }
  s_static_cache = malloc(total);
  if (!s_static_cache) {
    s_cache_row_count = 0;
    return false;
  }
  s_static_cache_size = total;
  return true;
}

static void cache_static_frame(Layer *layer, GContext *ctx) {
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
  int w = fb_bounds.size.w;
  int h = fb_bounds.size.h;
  bool circular = gbitmap_get_format(fb) == GBitmapFormat8BitCircular;
  if (!s_static_cache) {
    if (!alloc_static_cache(fb)) {
      graphics_release_frame_buffer(ctx, fb);
      return;
    }
  }
  if ((int)s_cache_row_count != h) {
    graphics_release_frame_buffer(ctx, fb);
    return;
  }
  if (circular) {
    for (int y = 0; y < h; y++) {
      uint16_t len = s_cache_row_len[y];
      if (!len) continue;
      GBitmapDataRowInfo info = gbitmap_get_data_row_info(fb, (uint16_t)y);
      s_cache_row_ptr[y] = info.data;
      memcpy(s_static_cache + s_cache_row_off[y],
             info.data + s_cache_row_x[y], len);
    }
  } else {
    const uint8_t *src = gbitmap_get_data(fb);
    int src_row = gbitmap_get_bytes_per_row(fb);
    s_cache_fb_ptr = (uint8_t *)src;
    s_cache_fb_stride = src_row;
    int copy_w = src_row < w ? src_row : w;
    for (int y = 0; y < h; y++) {
      memcpy(s_static_cache + s_cache_row_off[y], src + y * src_row,
             (size_t)(copy_w < (int)s_cache_row_len[y] ?
                      copy_w : (int)s_cache_row_len[y]));
    }
  }
  graphics_release_frame_buffer(ctx, fb);
  s_static_cache_valid = true;
}

static bool blit_static_cache(GContext *ctx) {
  if (!s_static_cache || !s_static_cache_size) {
    return false;
  }
  GBitmap *fb = graphics_capture_frame_buffer(ctx);
  if (!fb) {
    return false;
  }
  bool circular = gbitmap_get_format(fb) == GBitmapFormat8BitCircular;
  if (circular != s_cache_circular) {
    graphics_release_frame_buffer(ctx, fb);
    return false;
  }
  int h = s_cache_row_count;
  if (circular) {
    for (int y = 0; y < h; y++) {
      uint16_t len = s_cache_row_len[y];
      if (!len) continue;
      memcpy(s_cache_row_ptr[y] + s_cache_row_x[y],
             s_static_cache + s_cache_row_off[y], len);
    }
  } else {
    int dst_row = s_cache_fb_stride;
    for (int y = 0; y < h; y++) {
      uint16_t len = s_cache_row_len[y];
      if (!len) continue;
      memcpy(s_cache_fb_ptr + y * dst_row + s_cache_row_x[y],
             s_static_cache + s_cache_row_off[y], len);
    }
  }
  graphics_release_frame_buffer(ctx, fb);
  return true;
}
static void face_update_proc(Layer *layer, GContext *ctx) {
  bool redrawn = false;
  if (s_hour_only_update) {
    s_hour_only_update = false;
    if (s_static_cache && s_static_cache_size && blit_static_cache(ctx)) {
      face_draw_hours(ctx, &s_now);
      cache_static_frame(layer, ctx);
      redrawn = true;
    }
  }
  if (!redrawn && s_static_cache_valid && s_static_cache) {
    redrawn = blit_static_cache(ctx);
  }
  if (!redrawn) {
    face_draw_static(ctx, &s_now, s_quiet);
    cache_static_frame(layer, ctx);
  }
  face_draw_minutes(ctx, &s_now, GPoint(0, 0), s_quiet);
}

static void redraw_all(void) {
  s_static_cache_valid = false;
  s_hour_only_update = false;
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
  uint8_t refresh_mask = s_pending_data_refresh;
  s_pending_data_refresh = 0;
  if (complications_take_battery_dirty()) {
    refresh_mask |= DIRTY_BATTERY;
  }
  if (hour_changed || date_changed) {
    refresh_mask |= DIRTY_EVERYTHING;
  }
  bool dynamic_changed = update_dynamic_layers(refresh_mask);

  // Minutes are redrawn every minute. The static layer is only repainted
  // here when the hour/date, Quiet Time or a visible value changed.
  mark_minutes();
  if (hour_changed || date_changed || quiet_changed || dynamic_changed) {
    s_hour_only_update = hour_changed && !date_changed && !quiet_changed &&
                         !dynamic_changed &&
                         g_settings.style == WATCH_STYLE_BIG_HOUR &&
                         s_static_cache_valid && s_static_cache &&
                         s_static_cache_size > 0;
    mark_static();
  } else {
    s_hour_only_update = false;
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
      send_subscription_state();
    }
  }
}

static void connection_handler(bool connected) {
  (void)connected;
  // The dot is drawn dynamically; the next minute tick refreshes it without
  // invalidating the static cache.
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
         a.phone == b.phone && a.battery == b.battery &&
         a.weather_fields == b.weather_fields;
}

static void send_subscription_state(void) {
  DictionaryIterator *iter;
  if (app_message_outbox_begin(&iter) != APP_MSG_OK) {
    return;
  }
  ComplicationNeeds needs = complications_get_needs(s_quiet);
  dict_write_int32(iter, MESSAGE_KEY_NeedWeather, needs.weather ? 1 : 0);
  dict_write_int32(iter, MESSAGE_KEY_WeatherFields,
                   needs.weather ? needs.weather_fields : 0);
  dict_write_int32(iter, MESSAGE_KEY_NeedUnits, needs.units ? 1 : 0);
  dict_write_int32(iter, MESSAGE_KEY_NeedPhone, needs.phone ? 1 : 0);
  app_message_outbox_send();
}

static bool set_u8_field(uint8_t *field, int32_t raw) {
  uint8_t value = (uint8_t)raw;
  if (*field == value) {
    return false;
  }
  *field = value;
  return true;
}

static bool set_bool_field(bool *field, int32_t raw) {
  bool value = raw != 0;
  if (*field == value) {
    return false;
  }
  *field = value;
  return true;
}

static bool apply_settings_message(DictionaryIterator *iter) {
  bool changed = false;
  Tuple *t = dict_read_first(iter);
  while (t) {
    bool field_changed = false;
    if (t->key == MESSAGE_KEY_Slot12) {
      field_changed = set_u8_field(&g_settings.slots[0], t->value->int32);
    } else if (t->key == MESSAGE_KEY_Slot2) {
      field_changed = set_u8_field(&g_settings.slots[1], t->value->int32);
    } else if (t->key == MESSAGE_KEY_Slot4) {
      field_changed = set_u8_field(&g_settings.slots[2], t->value->int32);
    } else if (t->key == MESSAGE_KEY_Slot6) {
      field_changed = set_u8_field(&g_settings.slots[3], t->value->int32);
    } else if (t->key == MESSAGE_KEY_Slot8) {
      field_changed = set_u8_field(&g_settings.slots[4], t->value->int32);
    } else if (t->key == MESSAGE_KEY_Slot10) {
      field_changed = set_u8_field(&g_settings.slots[5], t->value->int32);
    } else if (t->key == MESSAGE_KEY_UnitsTemp) {
      field_changed = set_u8_field(&g_settings.temp_f, t->value->int32 != 0);
    } else if (t->key == MESSAGE_KEY_UnitsDistance) {
      field_changed = set_u8_field(&g_settings.distance_mi, t->value->int32 != 0);
    } else if (t->key == MESSAGE_KEY_UnitsWind) {
      field_changed = set_u8_field(&g_settings.wind_unit, t->value->int32);
    } else if (t->key == MESSAGE_KEY_ShowRing) {
      field_changed = set_bool_field(&g_settings.show_ring, t->value->int32);
    } else if (t->key == MESSAGE_KEY_HatchHours) {
      field_changed = set_bool_field(&g_settings.hatch_hours, t->value->int32);
    } else if (t->key == MESSAGE_KEY_SlotAbove) {
      field_changed = set_u8_field(&g_settings.above, t->value->int32);
    } else if (t->key == MESSAGE_KEY_SlotBelow) {
      field_changed = set_u8_field(&g_settings.below, t->value->int32);
    } else if (t->key == MESSAGE_KEY_TextColor) {
      field_changed = set_u8_field(&g_settings.text_color, t->value->int32);
    } else if (t->key == MESSAGE_KEY_AccentColor) {
      field_changed = set_u8_field(&g_settings.accent_color, t->value->int32);
    } else if (t->key == MESSAGE_KEY_WeatherIconColor) {
      field_changed = set_u8_field(&g_settings.icon_color, t->value->int32);
    } else if (t->key == MESSAGE_KEY_DateBlock) {
      field_changed = set_u8_field(&g_settings.date_block, t->value->int32);
    } else if (t->key == MESSAGE_KEY_QuietSlot12) {
      field_changed = set_u8_field(&g_settings.quiet_top, t->value->int32);
    } else if (t->key == MESSAGE_KEY_QuietSlotAbove) {
      field_changed = set_u8_field(&g_settings.quiet_above, t->value->int32);
    } else if (t->key == MESSAGE_KEY_Style) {
      field_changed = set_u8_field(&g_settings.style, t->value->int32);
    }
    if (field_changed) {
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
    s_pending_data_refresh = 0;
    complications_update_battery_listener(s_quiet);
    font_configure(g_settings.style, g_settings.hatch_hours);
    update_dynamic_layers(DIRTY_EVERYTHING);
    redraw_all();
  } else {
    ComplicationNeeds visible_needs = complications_get_needs(s_quiet);
    if (weather_changed && visible_needs.weather) {
      s_pending_data_refresh |= DIRTY_WEATHER;
    }
    if (phone_changed && visible_needs.phone) {
      s_pending_data_refresh |= DIRTY_PHONE;
    }
    if (quiet_changed) {
      s_cache_valid = false;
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

  s_static_cache_valid = false;
  s_hour_only_update = false;

  s_quiet = quiet_time_is_active();
  s_cache_valid = false;
  s_pending_data_refresh = 0;
  complications_update_battery_listener(s_quiet);
  update_dynamic_layers(DIRTY_EVERYTHING);
  redraw_all();
}

static void window_unload(Window *window) {
  if (s_face_layer) {
    layer_destroy(s_face_layer);
    s_face_layer = NULL;
  }
  if (s_static_cache) {
    free(s_static_cache);
    s_static_cache = NULL;
  }
  s_static_cache_size = 0;
  s_cache_row_count = 0;
  s_static_cache_valid = false;
  s_hour_only_update = false;
  s_cache_fb_ptr = NULL;
}

static void init(void) {
  settings_load();
  weather_load();
  phone_load();
  complications_init();
  font_init();
  font_configure(g_settings.style, g_settings.hatch_hours);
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
  // PebbleKit JS requests the subscription state once it is ready, so there
  // is no need to send an early copy that is normally dropped.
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
