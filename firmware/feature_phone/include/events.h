#ifndef EVENTS_H
#define EVENTS_H
#include <stdbool.h>
#include <stdint.h>

/* Tiny event queue. Tasks post events, the UI page that is on screen consumes them.
 * To add a feature: add an event type here, post it from your task, handle it in a page. */
typedef enum {
  EV_NONE = 0,
  EV_KEY_DOWN,      /* key = keycode_t */
  EV_KEY_UP,
  EV_MODEM,         /* SIM / signal / operator / registration changed */
  EV_CALL,          /* call state changed (modem_info()->call) */
  EV_TIME,          /* clock was (re)read from the modem */
  EV_BATT,          /* battery percent or charging changed */
  EV_ASSETS,        /* MMC asset loading finished (arg = number loaded) */
  EV_SMS,           /* arg = sms_event_t (modem.h) */
  EV_BLE,           /* arg = ble_state_t (ble.h) */
} ev_type_t;

typedef struct {
  uint8_t  type;
  uint8_t  key;
  uint16_t arg;
} event_t;

void ev_post(uint8_t type, uint8_t key, uint16_t arg);
bool ev_get(event_t *e);

#endif
