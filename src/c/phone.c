#include "phone.h"

#include <string.h>

#define PHONE_PERSIST_KEY 3
#define PHONE_STATE_VERSION 1

typedef struct {
  uint8_t version;
  uint8_t valid;
  int8_t battery;
} PhoneState;

static PhoneState s_phone;

static void phone_reset(void) {
  memset(&s_phone, 0, sizeof(s_phone));
  s_phone.version = PHONE_STATE_VERSION;
  s_phone.battery = -1;
}

void phone_load(void) {
  phone_reset();
  if (persist_exists(PHONE_PERSIST_KEY)) {
    PhoneState stored;
    int size = persist_read_data(PHONE_PERSIST_KEY, &stored, sizeof(stored));
    if (size == (int)sizeof(stored) &&
        stored.version == PHONE_STATE_VERSION) {
      s_phone = stored;
    }
  }
}

bool phone_handle_message(DictionaryIterator *iter) {
  PhoneState old = s_phone;
  bool touched = false;
  Tuple *t = dict_read_first(iter);
  while (t) {
    if (t->key == MESSAGE_KEY_PhoneBattery) {
      int value = (int)t->value->int32;
      if (value < 0) {
        s_phone.battery = -1;
      } else if (value > 100) {
        s_phone.battery = 100;
      } else {
        s_phone.battery = (int8_t)value;
      }
      s_phone.valid = 1;
      touched = true;
    }
    t = dict_read_next(iter);
  }
  if (touched &&
      (old.valid != s_phone.valid || old.battery != s_phone.battery)) {
    persist_write_data(PHONE_PERSIST_KEY, &s_phone, sizeof(s_phone));
    return true;
  }
  return false;
}

int phone_battery(void) {
  if (!s_phone.valid || s_phone.battery < 0) {
    return -1;
  }
  return s_phone.battery;
}
