#include "font.h"

#include "bezel_font_data.h"

#define CX 130
#define CY 130

#define BIG_LINE 115
#define BIG_INK_BOTTOM 115
#define DIGITAL_LINE 80
#define DIGITAL_INK_BOTTOM 80
#define DIGITAL_HATCH_HEIGHT 52
#define MID_LINE 44
#define MID_INK_BOTTOM 44
#define SMALL_LINE 18
#define SMALL_INK_BOTTOM 18
#define BEZEL_RADIUS 118
#define HATCH_HEIGHT 74

#define PER_CHAR_TRIG 1540  // 4.70 * PI / 100 radians in Pebble trig units
#define BEZEL_MAX_SPAN (56 * TRIG_MAX_ANGLE / 360)

static GFont s_big;
static GFont s_mid;
static GFont s_small;
static GFont s_digital;
static GBitmap *s_hatch;

#define BEZEL_MAX_DRAW_ITEMS 128
typedef struct {
  uint8_t glyph;
  uint8_t angle_index;
  int16_t x, y;
} BezelDrawItem;

static BezelDrawItem s_bezel_items[BEZEL_MAX_DRAW_ITEMS];
static int s_bezel_item_count;
static GColor s_bezel_color;

static int text_width(GFont font, const char *text) {
  GRect box = GRect(0, 0, 300, 200);
  GSize size = graphics_text_layout_get_content_size(
      text, font, box, GTextOverflowModeFill, GTextAlignmentLeft);
  return size.w;
}

static int bezel_glyph_index(uint8_t code) {
  if (code == '^') {
    code = 0xB0;  // strings use ^ as the degree placeholder
  }
  for (uint32_t i = 0; i < BEZEL_GLYPH_COUNT; i++) {
    if (s_bezel_codes[i] == code) {
      return (int)i;
    }
  }
  return -1;
}

static int palette_size(GBitmap *bitmap) {
  switch (gbitmap_get_format(bitmap)) {
    case GBitmapFormat1BitPalette: return 2;
    case GBitmapFormat2BitPalette: return 4;
    case GBitmapFormat4BitPalette: return 16;
    default: return 0;
  }
}

void font_init(void) {
  s_big = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_RAJDHANI_BIG));
  s_mid = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_RAJDHANI_MID));
  s_small = fonts_load_custom_font(
      resource_get_handle(RESOURCE_ID_RAJDHANI_SMALL));
  s_digital = fonts_load_custom_font(
      resource_get_handle(RESOURCE_ID_RAJDHANI_DIGITAL));
  s_hatch = gbitmap_create_with_resource(RESOURCE_ID_HATCH);
  s_bezel_item_count = 0;
}

void font_deinit(void) {
  if (s_big) {
    fonts_unload_custom_font(s_big);
    s_big = NULL;
  }
  if (s_mid) {
    fonts_unload_custom_font(s_mid);
    s_mid = NULL;
  }
  if (s_small) {
    fonts_unload_custom_font(s_small);
    s_small = NULL;
  }
  if (s_digital) {
    fonts_unload_custom_font(s_digital);
    s_digital = NULL;
  }
  if (s_hatch) {
    gbitmap_destroy(s_hatch);
    s_hatch = NULL;
  }
}

int font_draw_big(GContext *ctx, const char *text, int baseline_y,
                    GColor color) {
  graphics_context_set_text_color(ctx, color);
  int width = text_width(s_big, text);
  graphics_draw_text(ctx, text, s_big,
                     GRect(0, baseline_y - BIG_INK_BOTTOM, 260, BIG_LINE + 20),
                     GTextOverflowModeFill, GTextAlignmentCenter, NULL);
  return width;
}

void font_draw_hatch(GContext *ctx, const char *hour_text,
                       int baseline_y) {
  if (!s_hatch) {
    return;
  }
  int width = text_width(s_big, hour_text);
  int left = CX - width / 2;
  graphics_context_set_compositing_mode(ctx, GCompOpSet);
  graphics_draw_bitmap_in_rect(
      ctx, s_hatch,
      GRect(left, baseline_y - HATCH_HEIGHT, 103, HATCH_HEIGHT));
}

void font_draw_minutes(GContext *ctx, const char *text, int right_x,
                         int baseline_y, GColor color) {
  graphics_context_set_text_color(ctx, color);
  int width = text_width(s_mid, text);
  graphics_draw_text(ctx, text, s_mid,
                     GRect(right_x - width, baseline_y - MID_INK_BOTTOM,
                           width + 8, MID_LINE + 10),
                     GTextOverflowModeFill, GTextAlignmentLeft, NULL);
}

int font_draw_digital_time(GContext *ctx, const char *text, int baseline_y,
                           GColor color) {
  graphics_context_set_text_color(ctx, color);
  int width = text_width(s_digital, text);
  graphics_draw_text(ctx, text, s_digital,
                     GRect(0, baseline_y - DIGITAL_INK_BOTTOM, 260,
                           DIGITAL_LINE + 20),
                     GTextOverflowModeFill, GTextAlignmentCenter, NULL);
  return width;
}

void font_draw_digital_hatch(GContext *ctx, const char *time_text,
                             const char *hour_text, int baseline_y) {
  if (!s_hatch || !time_text || !hour_text || !*hour_text) {
    return;
  }
  int total_width = text_width(s_digital, time_text);
  int hour_width = text_width(s_digital, hour_text);
  if (hour_width <= 0) {
    return;
  }
  int left = (260 - total_width) / 2;
  graphics_context_set_compositing_mode(ctx, GCompOpSet);
  graphics_draw_bitmap_in_rect(
      ctx, s_hatch,
      GRect(left, baseline_y - DIGITAL_HATCH_HEIGHT, hour_width,
            DIGITAL_HATCH_HEIGHT));
}

static void degree_text(char *dst, size_t size, const char *src) {
  size_t o = 0;
  for (const char *p = src; *p && o + 3 < size; p++) {
    if (*p == '^') {
      dst[o++] = (char)0xC2;
      dst[o++] = (char)0xB0;
    } else {
      dst[o++] = *p;
    }
  }
  dst[o] = '\0';
}

void font_draw_small(GContext *ctx, const char *text, int align_x,
                       int baseline_y, GTextAlignment align, GColor color) {
  char buffer[80];
  degree_text(buffer, sizeof(buffer), text);
  graphics_context_set_text_color(ctx, color);
  int width = text_width(s_small, buffer);
  int x = align_x;
  if (align == GTextAlignmentCenter) {
    x -= width / 2;
  } else if (align == GTextAlignmentRight) {
    x -= width;
  }
  graphics_draw_text(ctx, buffer, s_small,
                     GRect(x, baseline_y - SMALL_INK_BOTTOM, width + 12,
                           SMALL_LINE + 10),
                     GTextOverflowModeFill, GTextAlignmentLeft, NULL);
}

// Kerning ratios, in hundredths, from Infocal's ArcTextComplication.
static int kerning(char c) {
  switch (c) {
    case ' ': return 40;
    case '%': return 92;
    case '-': return 38;
    case '.': return 25;
    case '0': return 66;
    case '1': return 41;
    case '2': return 60;
    case '3': return 63;
    case '4': return 67;
    case '5': return 63;
    case '6': return 64;
    case '7': return 53;
    case '8': return 67;
    case '9': return 64;
    case ':': return 25;
    case 'A': return 68;
    case 'B': return 68;
    case 'C': return 66;
    case 'D': return 68;
    case 'E': return 59;
    case 'F': return 56;
    case 'G': return 67;
    case 'H': return 71;
    case 'I': return 33;
    case 'K': return 68;
    case 'L': return 55;
    case 'M': return 89;
    case 'N': return 73;
    case 'O': return 68;
    case 'P': return 66;
    case 'R': return 67;
    case 'S': return 67;
    case 'T': return 55;
    case 'U': return 68;
    case 'W': return 100;
    case 'Y': return 64;
    case '^': return 47;
    default: return 60;
  }
}

static uint8_t bezel_angle_bucket(int rotation_deg) {
  rotation_deg = ((rotation_deg % 360) + 360) % 360;
  if (rotation_deg > 180) {
    rotation_deg -= 360;
  }
  if (rotation_deg < BEZEL_ANGLE_MIN) {
    rotation_deg = BEZEL_ANGLE_MIN;
  }
  int max_deg = BEZEL_ANGLE_MIN +
                BEZEL_ANGLE_STEP * (BEZEL_ANGLE_COUNT - 1);
  if (rotation_deg > max_deg) {
    rotation_deg = max_deg;
  }
  int index = (rotation_deg - BEZEL_ANGLE_MIN + BEZEL_ANGLE_STEP / 2) /
              BEZEL_ANGLE_STEP;
  if (index < 0) {
    index = 0;
  } else if (index >= BEZEL_ANGLE_COUNT) {
    index = BEZEL_ANGLE_COUNT - 1;
  }
  return (uint8_t)index;
}

static void queue_bezel_glyph(uint8_t code, int x, int y,
                              int rotation_deg) {
  int glyph_index = bezel_glyph_index(code);
  if (glyph_index < 0 || s_bezel_item_count >= BEZEL_MAX_DRAW_ITEMS) {
    return;
  }
  BezelDrawItem *item = &s_bezel_items[s_bezel_item_count++];
  item->glyph = (uint8_t)glyph_index;
  item->angle_index = bezel_angle_bucket(rotation_deg);
  item->x = (int16_t)x;
  item->y = (int16_t)y;
}

void font_arc_begin(void) {
  s_bezel_item_count = 0;
}

void font_draw_arc(GContext *ctx, const char *text, int slot_angle,
                   GColor color) {
  (void)ctx;
  s_bezel_color = color;
  if (!text || !*text) {
    return;
  }

  int base_deg = (slot_angle + 270) % 360;
  int sign = base_deg < 180 ? -1 : 1;
  int base_trig = (int32_t)base_deg * TRIG_MAX_ANGLE / 360;

  int total = 0;
  for (const char *p = text; *p; p++) {
    total += PER_CHAR_TRIG * kerning(*p) / 100;
  }
  // Long labels are squeezed slightly so they stay inside a slot's arc and
  // clear the tick markers on either side.
  int span = total > BEZEL_MAX_SPAN ? BEZEL_MAX_SPAN : total;
  int last = -span / 2;

  for (const char *p = text; *p; p++) {
    int ra = PER_CHAR_TRIG * kerning(*p) / 100;
    if (total > BEZEL_MAX_SPAN) {
      ra = ra * BEZEL_MAX_SPAN / total;
    }
    if (ra == 0) {
      continue;
    }
    last += ra;
    int angle = base_trig + (last - ra / 2) * sign;

    int angle_deg = (int)((int32_t)angle * 360 / TRIG_MAX_ANGLE);
    angle_deg = ((angle_deg % 360) + 360) % 360;

    int rotation_deg;
    if (angle_deg >= 180) {
      rotation_deg = angle_deg - 270;
    } else {
      rotation_deg = angle_deg - 90;
    }

    if (*p == ' ') {
      continue;
    }

    int32_t s = sin_lookup(angle);
    int32_t c = cos_lookup(angle);
    int x = CX + BEZEL_RADIUS * c / TRIG_MAX_RATIO;
    int y = CY + BEZEL_RADIUS * s / TRIG_MAX_RATIO;

    queue_bezel_glyph((uint8_t)*p, x, y, rotation_deg);
  }
}

void font_arc_flush(GContext *ctx) {
  if (s_bezel_item_count == 0) {
    return;
  }
  graphics_context_set_compositing_mode(ctx, GCompOpSet);
  for (int angle_index = 0; angle_index < BEZEL_ANGLE_COUNT; angle_index++) {
    bool needed = false;
    for (int i = 0; i < s_bezel_item_count; i++) {
      if (s_bezel_items[i].angle_index == angle_index) {
        needed = true;
        break;
      }
    }
    if (!needed) {
      continue;
    }
    GBitmap *atlas =
        gbitmap_create_with_resource(s_bezel_atlas_resources[angle_index]);
    if (!atlas) {
      continue;
    }
    GColor palette[16];
    int count = palette_size(atlas);
    GColor *old = gbitmap_get_palette(atlas);
    if (count > 16) {
      count = 16;
    }
    for (int j = 0; j < count; j++) {
      GColor tinted = s_bezel_color;
      if (old) {
        tinted.a = old[j].a;
      }
      palette[j] = tinted;
    }
    gbitmap_set_palette(atlas, palette, false);

    for (int i = 0; i < s_bezel_item_count; i++) {
      const BezelDrawItem *item = &s_bezel_items[i];
      if (item->angle_index != angle_index) {
        continue;
      }
      const BezelGlyphMetric *metric =
          &s_bezel_metrics[angle_index][item->glyph];
      if (!metric->w || !metric->h) {
        continue;
      }
      GBitmap *glyph = gbitmap_create_as_sub_bitmap(
          atlas, GRect(metric->x, metric->y, metric->w, metric->h));
      if (!glyph) {
        continue;
      }
      graphics_draw_bitmap_in_rect(
          ctx, glyph,
          GRect(item->x + metric->dx, item->y + metric->dy,
                metric->w, metric->h));
      gbitmap_destroy(glyph);
    }
    gbitmap_destroy(atlas);
  }
}
