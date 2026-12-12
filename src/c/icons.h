#pragma once

#include <pebble.h>

#include "weather.h"

void weather_icon_draw(GContext *ctx, GPoint center, WeatherIcon icon,
                       GColor color);
