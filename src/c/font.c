#include "font.h"

#include "bezel_font_data.h"

#include <string.h>

#include "settings.h"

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

// Cached pre-rendered glyphs: copying the small glyph bitmap is much cheaper
// in RAM than retaining whole 128px-wide angle atlases, while still avoiding
// repeated atlas resource loads on every static redraw.
#define GLYPH_CACHE_CAPACITY 48
typedef struct {
  GBitmap *bitmap;
  GColor palette[4];
  uint32_t last_used;
  uint8_t angle_index;
  uint8_t glyph_index;
  uint8_t palette_count;
  bool valid;
} GlyphCacheEntry;

static GlyphCacheEntry s_glyph_cache[GLYPH_CACHE_CAPACITY];
static uint32_t s_glyph_clock;
static GColor s_glyph_tint;
static bool s_glyph_tint_valid;

#define WIDTH_CACHE_SLOTS 8
#define WIDTH_CACHE_TEXT_MAX 20
typedef struct {
  GFont font;
  char text[WIDTH_CACHE_TEXT_MAX];
  int16_t width;
  uint32_t last_used;
  bool valid;
} WidthCacheEntry;

// Text layout is one of the most expensive parts of a redraw. Most measured
// strings (hours, date, weather, complication labels, digital hours) repeat
// between redraws, so keep a tiny LRU of recent measurements. The 60 minute
// labels get a direct lookup table instead so the minute ticks become cache
// hits after the first hour.
static WidthCacheEntry s_width_cache[WIDTH_CACHE_SLOTS];
static uint32_t s_width_clock;
static int16_t s_minute_widths[60];
static uint64_t s_minute_widths_valid;

static void width_cache_clear(void) {
  memset(s_width_cache, 0, sizeof(s_width_cache));
  memset(s_minute_widths, 0, sizeof(s_minute_widths));
  s_width_clock = 0;
  s_minute_widths_valid = 0;
}

static int measure_text_width(GFont font, const char *text) {
  GRect box = GRect(0, 0, 300, 200);
  GSize size = graphics_text_layout_get_content_size(
      text, font, box, GTextOverflowModeFill, GTextAlignmentLeft);
  return size.w;
}

static int text_width(GFont font, const char *text) {
  if (!text) {
    return 0;
  }
  size_t len = strlen(text);
  if (len > 0 && len < WIDTH_CACHE_TEXT_MAX) {
    for (int i = 0; i < WIDTH_CACHE_SLOTS; i++) {
      WidthCacheEntry *entry = &s_width_cache[i];
      if (entry->valid && entry->font == font &&
          strcmp(entry->text, text) == 0) {
        entry->last_used = ++s_width_clock;
        return entry->width;
      }
    }
  }
  int width = measure_text_width(font, text);
  if (len > 0 && len < WIDTH_CACHE_TEXT_MAX) {
    int slot = -1;
    uint32_t oldest = 0xffffffffu;
    for (int i = 0; i < WIDTH_CACHE_SLOTS; i++) {
      if (!s_width_cache[i].valid) {
        slot = i;
        break;
      }
      if (s_width_cache[i].last_used < oldest) {
        oldest = s_width_cache[i].last_used;
        slot = i;
      }
    }
    WidthCacheEntry *entry = &s_width_cache[slot];
    entry->font = font;
    memcpy(entry->text, text, len + 1);
    entry->width = (int16_t)width;
    entry->last_used = ++s_width_clock;
    entry->valid = true;
  }
  return width;
}

static int minute_text_width(const char *text) {
  if (text && text[0] >= '0' && text[0] <= '9' && text[1] >= '0' &&
      text[1] <= '9' && text[2] == '\0') {
    int index = (text[0] - '0') * 10 + (text[1] - '0');
    uint64_t bit = 1ull << index;
    if (s_minute_widths_valid & bit) {
      return s_minute_widths[index];
    }
    int width = measure_text_width(s_mid, text);
    s_minute_widths[index] = (int16_t)width;
    s_minute_widths_valid |= bit;
    return width;
  }
  return measure_text_width(s_mid, text);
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

static void glyph_cache_clear(void) {
  for (int i = 0; i < GLYPH_CACHE_CAPACITY; i++) {
    if (s_glyph_cache[i].valid && s_glyph_cache[i].bitmap) {
      gbitmap_destroy(s_glyph_cache[i].bitmap);
    }
    s_glyph_cache[i].bitmap = NULL;
    s_glyph_cache[i].valid = false;
    s_glyph_cache[i].last_used = 0;
  }
  s_glyph_clock = 0;
  s_glyph_tint_valid = false;
}

static void glyph_cache_retint(GColor color) {
  if (s_glyph_tint_valid && s_glyph_tint.argb == color.argb) {
    return;
  }
  for (int i = 0; i < GLYPH_CACHE_CAPACITY; i++) {
    GlyphCacheEntry *entry = &s_glyph_cache[i];
    if (!entry->valid || !entry->bitmap) {
      continue;
    }
    for (int j = 0; j < entry->palette_count; j++) {
      uint8_t alpha = entry->palette[j].a;
      entry->palette[j] = color;
      entry->palette[j].a = alpha;
    }
    gbitmap_set_palette(entry->bitmap, entry->palette, false);
  }
  s_glyph_tint = color;
  s_glyph_tint_valid = true;
}

static GlyphCacheEntry *glyph_cache_find(int angle_index, int glyph_index) {
  for (int i = 0; i < GLYPH_CACHE_CAPACITY; i++) {
    GlyphCacheEntry *entry = &s_glyph_cache[i];
    if (entry->valid && entry->angle_index == angle_index &&
        entry->glyph_index == glyph_index) {
      entry->last_used = ++s_glyph_clock;
      return entry;
    }
  }
  return NULL;
}

static GlyphCacheEntry *glyph_cache_alloc(void) {
  GlyphCacheEntry *victim = NULL;
  for (int i = 0; i < GLYPH_CACHE_CAPACITY; i++) {
    if (!s_glyph_cache[i].valid) {
      victim = &s_glyph_cache[i];
      break;
    }
  }
  if (!victim) {
    victim = &s_glyph_cache[0];
    for (int i = 1; i < GLYPH_CACHE_CAPACITY; i++) {
      if (s_glyph_cache[i].last_used < victim->last_used) {
        victim = &s_glyph_cache[i];
      }
    }
  }
  if (victim->bitmap) {
    gbitmap_destroy(victim->bitmap);
    victim->bitmap = NULL;
  }
  victim->valid = false;
  return victim;
}

static GlyphCacheEntry *glyph_cache_create(GBitmap *atlas,
                                           int angle_index,
                                           int glyph_index) {
  const BezelGlyphMetric *metric =
      &s_bezel_metrics[angle_index][glyph_index];
  if (!metric->w || !metric->h) {
    return NULL;
  }
  GlyphCacheEntry *entry = glyph_cache_alloc();
  entry->angle_index = (uint8_t)angle_index;
  entry->glyph_index = (uint8_t)glyph_index;
  GColor *old = gbitmap_get_palette(atlas);
  int count = palette_size(atlas);
  if (count <= 0) {
    count = 4;
  }
  if (count > 4) {
    count = 4;
  }
  entry->palette_count = (uint8_t)count;
  for (int j = 0; j < 4; j++) {
    entry->palette[j] = s_bezel_color;
    if (old && j < count) {
      entry->palette[j].a = old[j].a;
    }
  }
  GBitmap *copy = gbitmap_create_blank_with_palette(
      GSize(metric->w, metric->h), GBitmapFormat2BitPalette, entry->palette,
      false);
  if (!copy) {
    return NULL;
  }
  int dst_stride = gbitmap_get_bytes_per_row(copy);
  int src_stride = gbitmap_get_bytes_per_row(atlas);
  const uint8_t *src = gbitmap_get_data(atlas);
  uint8_t *dst = gbitmap_get_data(copy);
  for (int y = 0; y < metric->h; y++) {
    uint8_t *dst_row = dst + y * dst_stride;
    memset(dst_row, 0, dst_stride);
    int src_y = metric->y + y;
    for (int x = 0; x < metric->w; x++) {
      int src_x = metric->x + x;
      uint8_t byte = src[src_y * src_stride + (src_x >> 2)];
      uint8_t index = (byte >> ((3 - (src_x & 3)) * 2)) & 3;
      dst_row[x >> 2] |= index << ((3 - (x & 3)) * 2);
    }
  }
  entry->bitmap = copy;
  entry->last_used = ++s_glyph_clock;
  entry->valid = true;
  return entry;
}

static void load_font_if_needed(GFont *font, uint32_t resource_id) {
  if (!*font) {
    *font = fonts_load_custom_font(resource_get_handle(resource_id));
  }
}

static void unload_font_if_loaded(GFont *font) {
  if (*font) {
    fonts_unload_custom_font(*font);
    *font = NULL;
  }
}

void font_configure(uint8_t style, bool hatch_hours) {
  load_font_if_needed(&s_small, RESOURCE_ID_RAJDHANI_SMALL);
  if (style == WATCH_STYLE_BIG_HOUR) {
    load_font_if_needed(&s_big, RESOURCE_ID_RAJDHANI_BIG);
    load_font_if_needed(&s_mid, RESOURCE_ID_RAJDHANI_MID);
  } else {
    unload_font_if_loaded(&s_big);
    unload_font_if_loaded(&s_mid);
  }
  if (style == WATCH_STYLE_DIGITAL) {
    load_font_if_needed(&s_digital, RESOURCE_ID_RAJDHANI_DIGITAL);
  } else {
    unload_font_if_loaded(&s_digital);
  }
  bool needs_hatch = hatch_hours &&
                     (style == WATCH_STYLE_BIG_HOUR ||
                      style == WATCH_STYLE_DIGITAL);
  if (needs_hatch) {
    if (!s_hatch) {
      s_hatch = gbitmap_create_with_resource(RESOURCE_ID_HATCH);
    }
  } else if (s_hatch) {
    gbitmap_destroy(s_hatch);
    s_hatch = NULL;
  }
  width_cache_clear();
}

void font_init(void) {
  glyph_cache_clear();
  width_cache_clear();
  s_big = NULL;
  s_mid = NULL;
  s_small = NULL;
  s_digital = NULL;
  s_hatch = NULL;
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
  width_cache_clear();
  glyph_cache_clear();
}

int font_measure_big(const char *text) {
  return text_width(s_big, text);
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

int font_draw_minutes(GContext *ctx, const char *text, int right_x,
                      int baseline_y, GColor color) {
  graphics_context_set_text_color(ctx, color);
  int width = minute_text_width(text);
  graphics_draw_text(ctx, text, s_mid,
                     GRect(right_x - width, baseline_y - MID_INK_BOTTOM,
                           width + 8, MID_LINE + 10),
                     GTextOverflowModeFill, GTextAlignmentLeft, NULL);
  return width;
}

int font_draw_digital_time(GContext *ctx, const char *text, int baseline_y,
                           GColor color) {
  graphics_context_set_text_color(ctx, color);
  int width = measure_text_width(s_digital, text);
  graphics_draw_text(ctx, text, s_digital,
                     GRect(0, baseline_y - DIGITAL_INK_BOTTOM, 260,
                           DIGITAL_LINE + 20),
                     GTextOverflowModeFill, GTextAlignmentCenter, NULL);
  return width;
}

void font_draw_digital_hatch(GContext *ctx, const char *time_text,
                             const char *hour_text, int baseline_y,
                             int total_width) {
  if (!s_hatch || !time_text || !hour_text || !*hour_text) {
    return;
  }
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
  glyph_cache_retint(s_bezel_color);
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
    GBitmap *atlas = NULL;
    for (int i = 0; i < s_bezel_item_count; i++) {
      const BezelDrawItem *item = &s_bezel_items[i];
      if (item->angle_index != angle_index) {
        continue;
      }
      GlyphCacheEntry *entry =
          glyph_cache_find(angle_index, item->glyph);
      if (!entry) {
        if (!atlas) {
          atlas = gbitmap_create_with_resource(
              s_bezel_atlas_resources[angle_index]);
          if (!atlas) {
            break;
          }
        }
        entry = glyph_cache_create(atlas, angle_index, item->glyph);
      }
      if (!entry || !entry->bitmap) {
        continue;
      }
      const BezelGlyphMetric *metric =
          &s_bezel_metrics[angle_index][item->glyph];
      graphics_draw_bitmap_in_rect(
          ctx, entry->bitmap,
          GRect(item->x + metric->dx, item->y + metric->dy,
                metric->w, metric->h));
    }
    if (atlas) {
      gbitmap_destroy(atlas);
    }
  }
}
