#include "face.h"

#include <stdio.h>

#include "complications.h"
#include "font.h"
#include "icons.h"
#include "settings.h"
#include "weather.h"

#define SCREEN_W 260
#define SCREEN_H 260
#define CX (SCREEN_W / 2)
#define CY (SCREEN_H / 2)

#define RING_RADIUS 105

#define HOUR_BASELINE 162
#define DIGITAL_BASELINE 156

#define MINUTE_BASELINE 108
#define MINUTE_RIGHT 232

#define DATE_BASELINE 64
#define DATE_RIGHT 231

#define ABOVE_BASELINE DATE_BASELINE
#define ABOVE_WEATHER_BASELINE 74
#define ABOVE_ICON_Y 46
#define BELOW_BASELINE 191

#define ANALOG_HOUR_LENGTH 64
#define ANALOG_HOUR_SHOULDER 38
#define ANALOG_HOUR_BASE_HALF 3
#define ANALOG_HOUR_MAX_HALF 7
#define ANALOG_MINUTE_LENGTH 86
#define ANALOG_MINUTE_SHOULDER 58
#define ANALOG_MINUTE_BASE_HALF 3
#define ANALOG_MINUTE_MAX_HALF 6
#define ANALOG_MINUTE_MARKER_INNER 93
#define ANALOG_MINUTE_MARKER_OUTER 97
#define ANALOG_HOUR_MARKER_RADIUS 100

static GPoint point_at(int angle_deg, int radius) {
  int32_t angle = (int32_t)angle_deg * TRIG_MAX_ANGLE / 360;
  int32_t s = sin_lookup(angle);
  int32_t c = cos_lookup(angle);
  return GPoint(CX + radius * s / TRIG_MAX_RATIO,
                CY - radius * c / TRIG_MAX_RATIO);
}

static void draw_ring(GContext *ctx) {
  if (!g_settings.show_ring) {
    return;
  }
  graphics_context_set_stroke_color(ctx, GColorDarkGray);
  graphics_context_set_stroke_width(ctx, 2);

  GRect rect = GRect(CX - RING_RADIUS, CY - RING_RADIUS, RING_RADIUS * 2,
                     RING_RADIUS * 2);
  // Leave a ~15 px opening at each red marker, and omit the 1-3 o'clock
  // quadrant entirely, as in Infocal's digital layout.
  const int gap = 4;  // degrees, about 15 px at this radius
  graphics_draw_arc(ctx, rect, GOvalScaleModeFitCircle, DEG_TO_TRIGANGLE(334),
                    DEG_TO_TRIGANGLE(360));
  graphics_draw_arc(ctx, rect, GOvalScaleModeFitCircle, DEG_TO_TRIGANGLE(0),
                    DEG_TO_TRIGANGLE(30 - gap));
  if (g_settings.style != WATCH_STYLE_BIG_HOUR) {
    // Digital and Analog layouts do not have the big date/minutes block
    // cutting into the 1-3 o'clock quadrant, so keep the ring continuous.
    graphics_draw_arc(ctx, rect, GOvalScaleModeFitCircle,
                      DEG_TO_TRIGANGLE(30 + gap), DEG_TO_TRIGANGLE(90 - gap));
  }
  graphics_draw_arc(ctx, rect, GOvalScaleModeFitCircle,
                    DEG_TO_TRIGANGLE(90 + gap), DEG_TO_TRIGANGLE(150 - gap));
  graphics_draw_arc(ctx, rect, GOvalScaleModeFitCircle,
                    DEG_TO_TRIGANGLE(150 + gap), DEG_TO_TRIGANGLE(210 - gap));
  graphics_draw_arc(ctx, rect, GOvalScaleModeFitCircle,
                    DEG_TO_TRIGANGLE(210 + gap), DEG_TO_TRIGANGLE(270 - gap));
  graphics_draw_arc(ctx, rect, GOvalScaleModeFitCircle,
                    DEG_TO_TRIGANGLE(270 + gap), DEG_TO_TRIGANGLE(330 - gap));
}

static void draw_analog_minute_markers(GContext *ctx) {
  graphics_context_set_stroke_color(ctx, settings_text_color());
  for (int minute = 0; minute < 60; minute++) {
    int angle = minute * 6;
    GPoint a = point_at(angle, ANALOG_MINUTE_MARKER_INNER);
    GPoint b = point_at(angle, ANALOG_MINUTE_MARKER_OUTER);
    graphics_context_set_stroke_width(ctx, (minute % 5 == 0) ? 2 : 1);
    graphics_draw_line(ctx, a, b);
  }
}

static void draw_ticks(GContext *ctx) {
  graphics_context_set_stroke_color(ctx, settings_accent_color());
  graphics_context_set_fill_color(ctx, settings_accent_color());
  graphics_context_set_stroke_width(ctx, 4);
  for (int i = 1; i < 12; i += 2) {
    int angle = i * 30;
    GPoint a = point_at(angle, 112);
    GPoint b = point_at(angle, 124);
    graphics_draw_line(ctx, a, b);
    graphics_fill_circle(ctx, a, 2);
    graphics_fill_circle(ctx, b, 2);
  }
  if (g_settings.style != WATCH_STYLE_ANALOG) {
    return;
  }

  // The analog face adds the even-hour circles and a minute track inside
  // the bezel ring.
  for (int i = 0; i < 12; i += 2) {
    graphics_fill_circle(ctx, point_at(i * 30, ANALOG_HOUR_MARKER_RADIUS), 2);
  }
  draw_analog_minute_markers(ctx);
}

static void face_draw_bezel_complication(GContext *ctx, int slot,
                                         uint8_t type, struct tm *now) {
  if (slot < 0 || slot >= SLOT_COUNT || type == COMP_EMPTY) {
    return;
  }
  char label[40];
  complication_build_text(type, label, sizeof(label), now);
  if (!label[0]) {
    return;
  }
  font_draw_arc(ctx, label, settings_slot_angle(slot), settings_text_color());
}

static void draw_disconnected_dot_at(GContext *ctx, int x, int y) {
  if (connection_service_peek_pebble_app_connection()) {
    return;
  }
  graphics_context_set_fill_color(ctx, settings_accent_color());
  graphics_fill_circle(ctx, GPoint(x, y), 5);
}

static void draw_disconnected_dot(GContext *ctx, int text_width,
                                  int side_bearings, int center_y) {
  const int marker_tip = 20;
  int left_edge = g_settings.show_ring ? CX - RING_RADIUS : marker_tip;
  int text_left = CX - (text_width - side_bearings) / 2;
  int x = (left_edge + text_left) / 2;
  draw_disconnected_dot_at(ctx, x, center_y);
}

static void draw_hours(GContext *ctx, struct tm *now) {
  char hours[4];
  if (clock_is_24h_style()) {
    snprintf(hours, sizeof(hours), "%02d", now->tm_hour % 24);
  } else {
    int h = now->tm_hour % 12;
    if (h == 0) {
      h = 12;
    }
    snprintf(hours, sizeof(hours), "%d", h);
  }
  font_draw_big(ctx, hours, HOUR_BASELINE, settings_text_color());
  if (g_settings.hatch_hours) {
    font_draw_hatch(ctx, hours, HOUR_BASELINE);
  }
}

static void draw_minutes(GContext *ctx, struct tm *now, GPoint origin) {
  char minutes[4];
  snprintf(minutes, sizeof(minutes), "%02d", now->tm_min);
  font_draw_minutes(ctx, minutes, MINUTE_RIGHT - origin.x,
                    MINUTE_BASELINE - origin.y, settings_text_color());
}

static void draw_digital_time(GContext *ctx, struct tm *now, GPoint origin) {
  char hour[4];
  char time[8];
  if (clock_is_24h_style()) {
    snprintf(hour, sizeof(hour), "%02d", now->tm_hour % 24);
  } else {
    int h = now->tm_hour % 12;
    if (h == 0) {
      h = 12;
    }
    snprintf(hour, sizeof(hour), "%d", h);
  }
  snprintf(time, sizeof(time), "%s:%02d", hour, now->tm_min);
  int baseline = DIGITAL_BASELINE - origin.y;
  int width = font_draw_digital_time(ctx, time, baseline,
                                     settings_text_color());
  if (g_settings.hatch_hours) {
    font_draw_digital_hatch(ctx, time, hour, baseline, width);
  }
  draw_disconnected_dot(ctx, width, 4, CY);
}

static GPoint hand_local_to_screen(int32_t sin_a, int32_t cos_a,
                                   float along, float lateral,
                                   GPoint origin) {
  int32_t x = CX - origin.x +
              (int32_t)((along * sin_a + lateral * cos_a) /
                        TRIG_MAX_RATIO);
  int32_t y = CY - origin.y +
              (int32_t)((-along * cos_a + lateral * sin_a) /
                        TRIG_MAX_RATIO);
  return GPoint(x, y);
}

#define HAND_HATCH_MAX_SEGMENTS 32
typedef struct {
  float along_a, lateral_a, along_b, lateral_b;
} HandHatchSegment;

typedef struct {
  int32_t length, shoulder, base_half, max_half;
  int count;
  bool valid;
  HandHatchSegment segments[HAND_HATCH_MAX_SEGMENTS];
} HandHatchCache;

static HandHatchCache s_hand_hatch_cache;

static void build_hand_hatch_cache(int32_t length, int32_t shoulder,
                                   int32_t base_half, int32_t max_half) {
  HandHatchCache *cache = &s_hand_hatch_cache;
  cache->length = length;
  cache->shoulder = shoulder;
  cache->base_half = base_half;
  cache->max_half = max_half;
  cache->count = 0;
  cache->valid = true;

  float along[5] = {0, shoulder, length, shoulder, 0};
  float lateral[5] = {-base_half, -max_half, 0, max_half, base_half};
  for (float offset = -length - 2.0f; offset <= max_half + 2.0f;
       offset += 8.0f) {
    float hits[4][2];
    int count = 0;
    for (int i = 0; i < 5; i++) {
      int j = (i + 1) % 5;
      float fa = lateral[i] - along[i] - offset;
      float fb = lateral[j] - along[j] - offset;
      if ((fa > 0.0f) == (fb > 0.0f) || fa == fb) {
        continue;
      }
      float t = fa / (fa - fb);
      if (count < 4) {
        hits[count][0] = along[i] + t * (along[j] - along[i]);
        hits[count][1] = lateral[i] + t * (lateral[j] - lateral[i]);
        count++;
      }
    }
    for (int i = 0; i < count - 1; i++) {
      for (int j = i + 1; j < count; j++) {
        if (hits[j][0] < hits[i][0]) {
          float tr = hits[i][0];
          float tl = hits[i][1];
          hits[i][0] = hits[j][0];
          hits[i][1] = hits[j][1];
          hits[j][0] = tr;
          hits[j][1] = tl;
        }
      }
    }
    for (int i = 0; i + 1 < count; i += 2) {
      if (cache->count >= HAND_HATCH_MAX_SEGMENTS) {
        return;
      }
      HandHatchSegment *seg = &cache->segments[cache->count++];
      seg->along_a = hits[i][0];
      seg->lateral_a = hits[i][1];
      seg->along_b = hits[i + 1][0];
      seg->lateral_b = hits[i + 1][1];
    }
  }
}

static void draw_hand_hatch(GContext *ctx, int32_t sin_a, int32_t cos_a,
                            int32_t length, int32_t shoulder,
                            int32_t base_half, int32_t max_half,
                            GPoint origin) {
  HandHatchCache *cache = &s_hand_hatch_cache;
  if (!cache->valid || cache->length != length ||
      cache->shoulder != shoulder || cache->base_half != base_half ||
      cache->max_half != max_half) {
    build_hand_hatch_cache(length, shoulder, base_half, max_half);
  }
  graphics_context_set_stroke_color(ctx, GColorBlack);
  graphics_context_set_stroke_width(ctx, 1);
  for (int i = 0; i < cache->count; i++) {
    const HandHatchSegment *seg = &cache->segments[i];
    GPoint a = hand_local_to_screen(sin_a, cos_a, seg->along_a,
                                    seg->lateral_a, origin);
    GPoint b = hand_local_to_screen(sin_a, cos_a, seg->along_b,
                                    seg->lateral_b, origin);
    graphics_draw_line(ctx, a, b);
  }
}

static void fill_hand_polygon(GContext *ctx, int32_t sin_a, int32_t cos_a,
                              int32_t length, int32_t shoulder,
                              int32_t base_half, int32_t max_half,
                              GColor color, GPoint origin) {
  static GPoint points[5];
  points[0] = hand_local_to_screen(sin_a, cos_a, 0, -base_half, origin);
  points[1] = hand_local_to_screen(sin_a, cos_a, shoulder, -max_half,
                                   origin);
  points[2] = hand_local_to_screen(sin_a, cos_a, length, 0, origin);
  points[3] = hand_local_to_screen(sin_a, cos_a, shoulder, max_half,
                                   origin);
  points[4] = hand_local_to_screen(sin_a, cos_a, 0, base_half, origin);
  GPath path;
  path.num_points = 5;
  path.points = points;
  path.rotation = 0;
  path.offset = GPoint(0, 0);
  graphics_context_set_fill_color(ctx, color);
  gpath_draw_filled(ctx, &path);
}

static void draw_hand(GContext *ctx, int32_t angle, int32_t length,
                      int32_t shoulder, int32_t base_half,
                      int32_t max_half, bool hatch, GPoint origin) {
  int32_t sin_a = sin_lookup(angle);
  int32_t cos_a = cos_lookup(angle);
  // Draw a slightly larger black silhouette first for a 1px outside border.
  fill_hand_polygon(ctx, sin_a, cos_a, length + 1, shoulder,
                    base_half + 1, max_half + 1, GColorBlack, origin);
  fill_hand_polygon(ctx, sin_a, cos_a, length, shoulder, base_half,
                    max_half, settings_text_color(), origin);
  if (hatch) {
    draw_hand_hatch(ctx, sin_a, cos_a, length, shoulder, base_half,
                    max_half, origin);
  }
}

static void draw_analog_hands(GContext *ctx, struct tm *now, GPoint origin) {
  int hour = now->tm_hour % 12;
  int32_t hour_angle =
      (int32_t)((hour * 60 + now->tm_min) * TRIG_MAX_ANGLE / 720);
  int32_t minute_angle = now->tm_min * TRIG_MAX_ANGLE / 60;
  draw_hand(ctx, hour_angle, ANALOG_HOUR_LENGTH, ANALOG_HOUR_SHOULDER,
            ANALOG_HOUR_BASE_HALF, ANALOG_HOUR_MAX_HALF, false, origin);
  draw_hand(ctx, minute_angle, ANALOG_MINUTE_LENGTH,
            ANALOG_MINUTE_SHOULDER, ANALOG_MINUTE_BASE_HALF,
            ANALOG_MINUTE_MAX_HALF, g_settings.hatch_hours, origin);
  graphics_context_set_fill_color(ctx, settings_accent_color());
  graphics_fill_circle(ctx, GPoint(CX - origin.x, CY - origin.y), 3);
  draw_disconnected_dot_at(
      ctx, CX - (ANALOG_MINUTE_MARKER_INNER + ANALOG_HOUR_LENGTH) / 2, CY);
}

static void draw_date(GContext *ctx, struct tm *now) {
  if (g_settings.date_block == DATE_BLOCK_OFF) {
    return;
  }
  char date[16];
  complication_build_date_block(g_settings.date_block, date, sizeof(date),
                                now);
  if (!date[0]) {
    return;
  }
  font_draw_small(ctx, date, DATE_RIGHT, DATE_BASELINE,
                    GTextAlignmentRight, settings_text_color());

  graphics_context_set_fill_color(ctx, settings_accent_color());
  graphics_fill_rect(ctx, GRect(182, 69, 50, 3), 0, GCornerNone);
}

static void draw_center_complication(GContext *ctx, uint8_t type,
                                     struct tm *now, int baseline,
                                     int icon_y) {
  if (type == COMP_EMPTY) {
    return;
  }
  char label[40];
  complication_build_text(type, label, sizeof(label), now);
  if (!label[0]) {
    return;
  }
  font_draw_small(ctx, label, CX, baseline, GTextAlignmentCenter,
                    settings_text_color());

  if (type == COMP_WEATHER && g_weather.valid) {
    weather_icon_draw(ctx, GPoint(CX, icon_y), weather_icon(),
                      settings_icon_color());
  }
}

static void draw_above(GContext *ctx, struct tm *now, uint8_t type) {
  bool weather = type == COMP_WEATHER && g_weather.valid;
  int baseline = weather ? ABOVE_WEATHER_BASELINE : ABOVE_BASELINE;
  draw_center_complication(ctx, type, now, baseline, ABOVE_ICON_Y);
}

static void draw_below(GContext *ctx, struct tm *now) {
  draw_center_complication(ctx, g_settings.below, now, BELOW_BASELINE,
                           213);
}

static void draw_dynamic_time_complications(GContext *ctx, struct tm *now,
                                            bool quiet) {
  if (quiet) {
    if (g_settings.quiet_top == COMP_TIME) {
      font_arc_begin();
      face_draw_bezel_complication(ctx, 0, g_settings.quiet_top, now);
      font_arc_flush(ctx);
    }
    if (g_settings.quiet_above == COMP_TIME) {
      draw_above(ctx, now, g_settings.quiet_above);
    }
    return;
  }
  bool any_bezel = false;
  for (int i = 0; i < SLOT_COUNT; i++) {
    if (i == 1 && g_settings.style == WATCH_STYLE_BIG_HOUR) continue;
    if (g_settings.slots[i] == COMP_TIME) {
      any_bezel = true;
      break;
    }
  }
  if (any_bezel) {
    font_arc_begin();
    for (int i = 0; i < SLOT_COUNT; i++) {
      if (i == 1 && g_settings.style == WATCH_STYLE_BIG_HOUR) continue;
      if (g_settings.slots[i] == COMP_TIME) {
        face_draw_bezel_complication(ctx, i, g_settings.slots[i], now);
      }
    }
    font_arc_flush(ctx);
  }
  if (g_settings.above == COMP_TIME) {
    draw_above(ctx, now, g_settings.above);
  }
  if (g_settings.below == COMP_TIME) {
    draw_center_complication(ctx, g_settings.below, now, BELOW_BASELINE, 213);
  }
}

static void draw_big_hour_dot(GContext *ctx, struct tm *now) {
  char hours[4];
  if (clock_is_24h_style()) {
    snprintf(hours, sizeof(hours), "%02d", now->tm_hour % 24);
  } else {
    int h = now->tm_hour % 12;
    if (h == 0) {
      h = 12;
    }
    snprintf(hours, sizeof(hours), "%d", h);
  }
  draw_disconnected_dot(ctx, font_measure_big(hours), 14, CY - 1);
}

void face_draw_static(GContext *ctx, struct tm *now, bool quiet) {
  graphics_context_set_antialiased(ctx, true);
  graphics_context_set_fill_color(ctx, GColorBlack);
  graphics_fill_rect(ctx, GRect(0, 0, SCREEN_W, SCREEN_H), 0, GCornerNone);

  // Quiet Time hides the ring, ticks and most complications, using its own
  // complication choices for the 12 o'clock slot and above the hour.
  if (!quiet) {
    draw_ring(ctx);
    draw_ticks(ctx);
    font_arc_begin();
    for (int i = 0; i < SLOT_COUNT; i++) {
      if (i == 1 && g_settings.style == WATCH_STYLE_BIG_HOUR) {
        continue;
      }
      if (g_settings.slots[i] == COMP_TIME) {
        continue;
      }
      face_draw_bezel_complication(ctx, i, g_settings.slots[i], now);
    }
    font_arc_flush(ctx);
  } else {
    if (g_settings.style == WATCH_STYLE_ANALOG) {
      draw_analog_minute_markers(ctx);
    }
    if (g_settings.quiet_top != COMP_TIME) {
      font_arc_begin();
      face_draw_bezel_complication(ctx, 0, g_settings.quiet_top, now);
      font_arc_flush(ctx);
    }
  }

  if (g_settings.style == WATCH_STYLE_BIG_HOUR) {
    draw_hours(ctx, now);
  }

  uint8_t above_type = quiet ? g_settings.quiet_above : g_settings.above;
  if (above_type != COMP_TIME) {
    draw_above(ctx, now, above_type);
  }
  if (g_settings.style == WATCH_STYLE_BIG_HOUR) {
    draw_date(ctx, now);
  }
  if (!quiet && g_settings.below != COMP_TIME) {
    draw_below(ctx, now);
  }
}

void face_draw_hours(GContext *ctx, struct tm *now) {
  // This rectangle covers the large hour glyphs and their hatch for every
  // digit combination while staying inside the ring/ticks and clear of the
  // date, centre complications and bezel labels.
  graphics_context_set_antialiased(ctx, true);
  graphics_context_set_fill_color(ctx, GColorBlack);
  graphics_fill_rect(ctx, GRect(45, 76, 170, 92), 0, GCornerNone);
  draw_hours(ctx, now);
}

void face_draw_minutes(GContext *ctx, struct tm *now, GPoint origin,
                       bool quiet) {
  // Child layers draw in local coordinates, so shift the fixed layout into
  // this small layer's frame.
  graphics_context_set_antialiased(ctx, true);
  draw_dynamic_time_complications(ctx, now, quiet);
  if (g_settings.style == WATCH_STYLE_DIGITAL) {
    draw_digital_time(ctx, now, origin);
  } else if (g_settings.style == WATCH_STYLE_BIG_HOUR) {
    draw_minutes(ctx, now, origin);
    draw_big_hour_dot(ctx, now);
  } else {
    draw_analog_hands(ctx, now, origin);
  }
}
