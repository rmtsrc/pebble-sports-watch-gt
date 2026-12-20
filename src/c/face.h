#pragma once

#include <pebble.h>

void face_draw_static(GContext *ctx, struct tm *now, bool quiet);
// Redraws only the Big Hour digits and their hatch in place, used when the
// hour changes and the rest of the static cache is still valid.
void face_draw_hours(GContext *ctx, struct tm *now);
void face_draw_minutes(GContext *ctx, struct tm *now, GPoint origin, bool quiet);
