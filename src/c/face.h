#pragma once

#include <pebble.h>

void face_draw_static(GContext *ctx, struct tm *now, bool quiet);
void face_draw_minutes(GContext *ctx, struct tm *now, GPoint origin, bool quiet);
