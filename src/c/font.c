#include "font.h"

#include "bezel_font_data.h"

#include <stdlib.h>

#define CX 130
#define CY 130

#define BIG_LINE 115
#define BIG_INK_BOTTOM 115
#define MID_LINE 44
#define MID_INK_BOTTOM 44
#define SMALL_LINE 18
#define SMALL_INK_BOTTOM 18
#define BEZEL_RADIUS 118
#define BEZEL_STRAIGHT_RADIUS 116
#define HATCH_HEIGHT 74

#define PER_CHAR_TRIG 1540  // 4.70 * PI / 100 radians in Pebble trig units
#define BEZEL_MAX_SPAN (56 * TRIG_MAX_ANGLE / 360)

static GFont s_big;
static GFont s_mid;
static GFont s_small;
static GBitmap *s_hatch;
static GBitmap *s_bezel_bitmaps[BEZEL_GLYPH_COUNT];
static GColor *s_glyph_palettes[BEZEL_GLYPH_COUNT];
static uint32_t s_glyph_tint_argb;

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
    if (s_bezel_glyphs[i].code == code) {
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

static void tint_glyphs(GColor color) {
  if (color.argb == s_glyph_tint_argb) {
    return;
  }
  for (uint32_t i = 0; i < BEZEL_GLYPH_COUNT; i++) {
    GBitmap *bitmap = s_bezel_bitmaps[i];
    if (!bitmap) {
      continue;
    }
    int count = palette_size(bitmap);
    GColor *old = gbitmap_get_palette(bitmap);
    if (count <= 0 || !old) {
      continue;
    }
    GColor *palette = s_glyph_palettes[i];
    if (!palette) {
      palette = malloc(sizeof(GColor) * count);
      if (!palette) {
        continue;
      }
      s_glyph_palettes[i] = palette;
    }
    for (int j = 0; j < count; j++) {
      GColor8 tinted = color;
      tinted.a = old[j].a;
      palette[j] = tinted;
    }
    gbitmap_set_palette(bitmap, palette, false);
  }
  s_glyph_tint_argb = color.argb;
}

void font_init(void) {
  s_big = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_RAJDHANI_BIG));
  s_mid = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_RAJDHANI_MID));
  s_small = fonts_load_custom_font(
      resource_get_handle(RESOURCE_ID_RAJDHANI_SMALL));
  s_hatch = gbitmap_create_with_resource(RESOURCE_ID_HATCH);
  s_glyph_tint_argb = 0;
  for (uint32_t i = 0; i < BEZEL_GLYPH_COUNT; i++) {
    s_glyph_palettes[i] = NULL;
    s_bezel_bitmaps[i] = gbitmap_create_with_resource(s_bezel_glyphs[i].resource);
  }
  tint_glyphs(GColorWhite);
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
  if (s_hatch) {
    gbitmap_destroy(s_hatch);
    s_hatch = NULL;
  }
  for (uint32_t i = 0; i < BEZEL_GLYPH_COUNT; i++) {
    if (s_bezel_bitmaps[i]) {
      gbitmap_destroy(s_bezel_bitmaps[i]);
      s_bezel_bitmaps[i] = NULL;
    }
    if (s_glyph_palettes[i]) {
      free(s_glyph_palettes[i]);
      s_glyph_palettes[i] = NULL;
    }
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

static void draw_bezel_glyph(GContext *ctx, int glyph_index, int x, int y,
                             int rotation_deg) {
  if (glyph_index < 0 || !s_bezel_bitmaps[glyph_index]) {
    return;
  }
  const BezelGlyph *glyph = &s_bezel_glyphs[glyph_index];
  rotation_deg = ((rotation_deg % 360) + 360) % 360;
  int rotation = rotation_deg * TRIG_MAX_ANGLE / 360;
  graphics_draw_rotated_bitmap(ctx, s_bezel_bitmaps[glyph_index],
                               GPoint(glyph->w / 2, glyph->h / 2),
                               rotation, GPoint(x, y));
}

void font_draw_arc(GContext *ctx, const char *text, int slot_angle,
                     GColor color) {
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

  graphics_context_set_compositing_mode(ctx, GCompOpSet);
  tint_glyphs(color);

  // At 12 and 6 the two characters straddling the centre stay upright, while
  // the outer characters follow the bezel curve like the other labels.
  if (slot_angle == 0 || slot_angle == 180) {
    int32_t half = span / 2;
    for (const char *p = text; *p; p++) {
      int ra = PER_CHAR_TRIG * kerning(*p) / 100;
      if (total > BEZEL_MAX_SPAN) {
        ra = ra * BEZEL_MAX_SPAN / total;
      }
      if (ra == 0) {
        continue;
      }
      last += ra;
      int center = last - ra / 2;
      int angle = base_trig + center * sign;
      int32_t s = sin_lookup(angle);
      int32_t c = cos_lookup(angle);
      int x = CX + BEZEL_STRAIGHT_RADIUS * c / TRIG_MAX_RATIO;
      int y = CY + BEZEL_STRAIGHT_RADIUS * s / TRIG_MAX_RATIO;

      // The two characters straddling 12/6 stay upright. The outer
      // characters wrap around the bezel with the rest of the circle.
      int32_t frac = half ? (int32_t)center * 256 / half : 0;
      int32_t af = frac < 0 ? -frac : frac;
      int32_t weight = 0;
      if (af > 64) {
        weight = (af - 64) * 256 / (256 - 64);
      }
      int rot = (int)((int32_t)center * sign * 360 / TRIG_MAX_ANGLE) * 90 /
                100 * (int)weight / 256;

      if (*p != ' ') {
        draw_bezel_glyph(ctx, bezel_glyph_index((uint8_t)*p), x, y, rot);
      }
    }
    return;
  }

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
    rotation_deg = ((rotation_deg % 360) + 360) % 360;

    if (*p == ' ') {
      continue;
    }

    int32_t s = sin_lookup(angle);
    int32_t c = cos_lookup(angle);
    int x = CX + BEZEL_RADIUS * c / TRIG_MAX_RATIO;
    int y = CY + BEZEL_RADIUS * s / TRIG_MAX_RATIO;

    draw_bezel_glyph(ctx, bezel_glyph_index((uint8_t)*p), x, y,
                     rotation_deg);
  }
}

