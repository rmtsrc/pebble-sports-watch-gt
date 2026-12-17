#pragma once

#include <pebble.h>

void phone_load(void);

// Returns true when the message contained a phone state update.
bool phone_handle_message(DictionaryIterator *iter);

// Phone battery percentage, or -1 when unavailable.
int phone_battery(void);
