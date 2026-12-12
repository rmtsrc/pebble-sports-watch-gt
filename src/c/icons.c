#include "icons.h"

static void draw_sun(GContext *ctx, GPoint c, int radius, GColor color) {
  graphics_context_set_fill_color(ctx, color);
  graphics_context_set_stroke_color(ctx, color);
  graphics_context_set_stroke_width(ctx, 2);
  graphics_fill_circle(ctx, c, radius);
  int r0 = radius + 2;
  int r1 = radius + 5;
  static const int dx[8] = {0, 1, 1, 1, 0, -1, -1, -1};
  static const int dy[8] = {-1, -1, 0, 1, 1, 1, 0, -1};
  for (int i = 0; i < 8; i++) {
    graphics_draw_line(ctx, GPoint(c.x + dx[i] * r0, c.y + dy[i] * r0),
                       GPoint(c.x + dx[i] * r1, c.y + dy[i] * r1));
  }
}

static void draw_cloud(GContext *ctx, GPoint c, int width, GColor color) {
  int r = width / 4;
  graphics_context_set_fill_color(ctx, color);
  graphics_fill_circle(ctx, GPoint(c.x - r, c.y), r);
  graphics_fill_circle(ctx, GPoint(c.x, c.y - r / 2), r + 1);
  graphics_fill_circle(ctx, GPoint(c.x + r + 1, c.y), r);
  graphics_fill_rect(ctx, GRect(c.x - r, c.y, r * 2 + r + 1, r + 2), r,
                     GCornerBottomLeft | GCornerBottomRight);
}

void weather_icon_draw(GContext *ctx, GPoint center, WeatherIcon icon,
                       GColor color) {
  graphics_context_set_antialiased(ctx, true);

  switch (icon) {
    case WEATHER_ICON_CLEAR:
      draw_sun(ctx, GPoint(center.x, center.y), 6, color);
      break;

    case WEATHER_ICON_NIGHT:
      graphics_context_set_fill_color(ctx, color);
      graphics_fill_circle(ctx, GPoint(center.x - 1, center.y), 7);
      graphics_context_set_fill_color(ctx, GColorBlack);
      graphics_fill_circle(ctx, GPoint(center.x + 3, center.y - 3), 6);
      break;

    case WEATHER_ICON_PARTLY:
      draw_sun(ctx, GPoint(center.x - 6, center.y - 5), 4, color);
      draw_cloud(ctx, GPoint(center.x + 1, center.y + 2), 20, color);
      break;

    case WEATHER_ICON_PARTLY_NIGHT:
      graphics_context_set_fill_color(ctx, color);
      graphics_fill_circle(ctx, GPoint(center.x - 7, center.y - 6), 5);
      graphics_context_set_fill_color(ctx, GColorBlack);
      graphics_fill_circle(ctx, GPoint(center.x - 3, center.y - 9), 5);
      draw_cloud(ctx, GPoint(center.x + 2, center.y + 2), 20, color);
      break;

    case WEATHER_ICON_CLOUDY:
      draw_cloud(ctx, GPoint(center.x, center.y - 2), 24, color);
      break;

    case WEATHER_ICON_DRIZZLE:
      draw_cloud(ctx, GPoint(center.x, center.y - 3), 24, color);
      graphics_context_set_stroke_color(ctx, color);
      graphics_context_set_stroke_width(ctx, 2);
      graphics_draw_line(ctx, GPoint(center.x - 5, center.y + 6),
                         GPoint(center.x - 6, center.y + 9));
      graphics_draw_line(ctx, GPoint(center.x + 4, center.y + 6),
                         GPoint(center.x + 3, center.y + 9));
      break;

    case WEATHER_ICON_RAIN:
      draw_cloud(ctx, GPoint(center.x, center.y - 3), 24, color);
      graphics_context_set_stroke_color(ctx, color);
      graphics_context_set_stroke_width(ctx, 2);
      for (int i = -1; i <= 1; i++) {
        graphics_draw_line(ctx, GPoint(center.x + i * 7, center.y + 6),
                           GPoint(center.x + i * 7 - 2, center.y + 11));
      }
      break;

    case WEATHER_ICON_SLEET:
      draw_cloud(ctx, GPoint(center.x, center.y - 3), 24, color);
      graphics_context_set_stroke_color(ctx, color);
      graphics_context_set_stroke_width(ctx, 2);
      graphics_draw_line(ctx, GPoint(center.x - 5, center.y + 5),
                         GPoint(center.x - 7, center.y + 11));
      graphics_context_set_fill_color(ctx, color);
      graphics_fill_circle(ctx, GPoint(center.x + 4, center.y + 9), 2);
      break;

    case WEATHER_ICON_SNOW:
      draw_cloud(ctx, GPoint(center.x, center.y - 3), 24, color);
      graphics_context_set_fill_color(ctx, color);
      for (int i = -1; i <= 1; i++) {
        graphics_fill_circle(ctx, GPoint(center.x + i * 7, center.y + 9), 2);
      }
      break;

    case WEATHER_ICON_STORM:
      draw_cloud(ctx, GPoint(center.x, center.y - 3), 24, color);
      graphics_context_set_stroke_color(ctx, color);
      graphics_context_set_stroke_width(ctx, 3);
      graphics_draw_line(ctx, GPoint(center.x + 2, center.y + 4),
                         GPoint(center.x - 3, center.y + 10));
      graphics_draw_line(ctx, GPoint(center.x - 3, center.y + 10),
                         GPoint(center.x + 1, center.y + 10));
      graphics_draw_line(ctx, GPoint(center.x + 1, center.y + 10),
                         GPoint(center.x - 2, center.y + 16));
      break;

    case WEATHER_ICON_FOG:
      graphics_context_set_stroke_color(ctx, color);
      graphics_context_set_stroke_width(ctx, 3);
      graphics_draw_line(ctx, GPoint(center.x - 11, center.y - 6),
                         GPoint(center.x + 11, center.y - 6));
      graphics_draw_line(ctx, GPoint(center.x - 8, center.y),
                         GPoint(center.x + 8, center.y));
      graphics_draw_line(ctx, GPoint(center.x - 11, center.y + 6),
                         GPoint(center.x + 11, center.y + 6));
      graphics_draw_line(ctx, GPoint(center.x - 5, center.y + 12),
                         GPoint(center.x + 5, center.y + 12));
      break;

    default:
      draw_cloud(ctx, GPoint(center.x, center.y - 2), 24, color);
      break;
  }
}
