#pragma once

#include <pebble.h>

// Builds the label shown in one bezel slot. Buffers should be at least 32
// bytes; the label is always zero terminated.
void complication_build_text(uint8_t type, char *buffer, size_t size,
                             struct tm *now);

// Builds the small date line above the minutes. DATE_BLOCK_OFF produces an
// empty string.
void complication_build_date_block(uint8_t format, char *buffer, size_t size,
                                   struct tm *now);

typedef struct {
  bool weather;
  bool units;
  bool phone;
  bool battery;
  uint16_t weather_fields;
} ComplicationNeeds;

// Which complication data sources are needed by the currently visible
// complications. Quiet Time hides everything except a 12 o'clock battery.
ComplicationNeeds complications_get_needs(bool quiet);

// Battery state is updated by the battery service callback so the minute
// repaint does not need to poll the service. The listener is subscribed only
// while a visible complication needs it; pass the current Quiet Time state.
void complications_init(void);
void complications_deinit(void);
void complications_update_battery_listener(bool quiet);

// True once after the battery service reports a change since the last call.
bool complications_take_battery_dirty(void);

// True for complications backed by health_service_sum_today().
bool complication_is_health(uint8_t type);

// True for complications that consume weather plugin data.
bool complication_uses_weather(uint8_t type);

// True for complications whose visible value can change on a minute tick.
bool complication_is_time_based(uint8_t type);
