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
