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

#define MINUTE_BASELINE 108
#define MINUTE_RIGHT 232

#define DATE_BASELINE 64
#define DATE_RIGHT 231

#define ABOVE_BASELINE DATE_BASELINE
#define ABOVE_WEATHER_BASELINE 74
#define ABOVE_ICON_Y 46
#define BELOW_BASELINE 191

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
  graphics_draw_arc(ctx, rect, GOvalScaleModeFitCircle,
                    DEG_TO_TRIGANGLE(90 + gap), DEG_TO_TRIGANGLE(150 - gap));
  graphics_draw_arc(ctx, rect, GOvalScaleModeFitCircle,
                    DEG_TO_TRIGANGLE(150 + gap), DEG_TO_TRIGANGLE(210 - gap));
  graphics_draw_arc(ctx, rect, GOvalScaleModeFitCircle,
                    DEG_TO_TRIGANGLE(210 + gap), DEG_TO_TRIGANGLE(270 - gap));
  graphics_draw_arc(ctx, rect, GOvalScaleModeFitCircle,
                    DEG_TO_TRIGANGLE(270 + gap), DEG_TO_TRIGANGLE(330 - gap));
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
}

static void face_draw_bezel_complication(GContext *ctx, int slot,
                                         uint8_t type, struct tm *now) {
  if (slot < 0 || slot >= SLOT_COUNT || slot == 1 ||
      type == COMP_EMPTY) {
    return;
  }
  char label[40];
  complication_build_text(type, label, sizeof(label), now);
  if (!label[0]) {
    return;
  }
  font_draw_arc(ctx, label, settings_slot_angle(slot), settings_text_color());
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
  int width = font_draw_big(ctx, hours, HOUR_BASELINE, settings_text_color());
  if (g_settings.hatch_hours) {
    font_draw_hatch(ctx, hours, HOUR_BASELINE);
  }

  // Infocal shows a small dot just left of the hours when the phone is not
  // connected. Centre it in the empty space between the guide ring and the
  // left edge of the hour glyphs. If the ring is hidden, use the inner tip of
  // the 9 o'clock marker (x = 20) as the left boundary instead.
  if (!connection_service_peek_pebble_app_connection()) {
    const int radius = 5;
    const int marker_tip = 20;
    const int side_bearings = 14;  // big font's left + right padding
    int left_edge = g_settings.show_ring ? CX - RING_RADIUS : marker_tip;
    int hour_left = CX - (width - side_bearings) / 2;
    int x = (left_edge + hour_left) / 2;
    graphics_context_set_fill_color(ctx, settings_accent_color());
    graphics_fill_circle(ctx, GPoint(x, CY - 1), radius);
  }
}

static void draw_minutes(GContext *ctx, struct tm *now, GPoint origin) {
  char minutes[4];
  snprintf(minutes, sizeof(minutes), "%02d", now->tm_min);
  font_draw_minutes(ctx, minutes, MINUTE_RIGHT - origin.x,
                      MINUTE_BASELINE - origin.y, settings_text_color());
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
      face_draw_bezel_complication(ctx, i, g_settings.slots[i], now);
    }
    font_arc_flush(ctx);
  } else {
    font_arc_begin();
    face_draw_bezel_complication(ctx, 0, g_settings.quiet_top, now);
    font_arc_flush(ctx);
  }

  draw_hours(ctx, now);

  draw_above(ctx, now, quiet ? g_settings.quiet_above : g_settings.above);
  draw_date(ctx, now);
  if (!quiet) {
    draw_below(ctx, now);
  }
}

void face_draw_minutes(GContext *ctx, struct tm *now, GPoint origin) {
  // Child layers draw in local coordinates, so shift the fixed layout into
  // this small layer's frame.
  graphics_context_set_antialiased(ctx, true);
  draw_minutes(ctx, now, origin);
}
