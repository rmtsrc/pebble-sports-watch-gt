#pragma once

#include <pebble.h>

// Native-size Infocal fonts converted from the original BMFont pages.
void font_init(void);
void font_deinit(void);

// Load only the fonts and hatch bitmap needed by the active style/toggle.
void font_configure(uint8_t style, bool hatch_hours);

// Large centre digits, drawn centred on the screen with the ink bottom at
// baseline_y. Returns the advance width in pixels.
int font_draw_big(GContext *ctx, const char *text, int baseline_y,
                    GColor color);

// Advance width of large centre digits without drawing.
int font_measure_big(const char *text);

// The triangular hatch glyph from the big font, aligned over the hour text.
void font_draw_hatch(GContext *ctx, const char *hour_text, int baseline_y);

// Minute digits. Returns the measured text width in pixels.
int font_draw_minutes(GContext *ctx, const char *text, int right_x,
                      int baseline_y, GColor color);

// Combined hours and minutes for Digital style, centred on the screen.
// Returns the advance width in pixels.
int font_draw_digital_time(GContext *ctx, const char *text, int baseline_y,
                           GColor color);

// The hatch pattern clipped to the hour portion of a Digital-style time.
// Pass the full time width already returned by font_draw_digital_time().
void font_draw_digital_hatch(GContext *ctx, const char *time_text,
                             const char *hour_text, int baseline_y,
                             int total_width);

// Small text (date, weather, centre complications), with the ink bottom at
// baseline_y. `align_x` is the left/centre/right anchor.
void font_draw_small(GContext *ctx, const char *text, int align_x,
                       int baseline_y, GTextAlignment align, GColor color);

// Bezel text using the generated pre-rotated glyph atlases. Queue all slots
// between font_arc_begin() and font_arc_flush() so each rotated atlas is
// loaded only once per redraw. `slot_angle` uses the watchface convention:
// 0 = 12 o'clock, clockwise.
void font_arc_begin(void);
void font_draw_arc(GContext *ctx, const char *text, int slot_angle,
                     GColor color);
void font_arc_flush(GContext *ctx);

