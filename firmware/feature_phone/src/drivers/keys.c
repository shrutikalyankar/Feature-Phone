#include "keys.h"
#include "config.h"
#include "events.h"
#include "sys_time.h"
#include "tca8418.h"
#include "lp5030.h"
#include "rtt_min.h"
#include "settings.h"

#define KEY_POLL_MS 10u

typedef struct { uint8_t tca; uint8_t key; int8_t led; } keymap_t;

/* TCA8418 key number = row*10 + col + 1 (schematic sheets 12 and 13) */
static const keymap_t map[] = {
  {  1, K_1, -1 }, {  2, K_2, -1 }, {  3, K_3, -1 }, {  4, K_A, -1 },
  { 11, K_4, -1 }, { 12, K_5, -1 }, { 13, K_6, -1 }, { 14, K_B, -1 },
  { 21, K_7, -1 }, { 22, K_8, -1 }, { 23, K_9, -1 }, { 24, K_C, -1 },
  { 31, K_STAR, -1 }, { 32, K_0, -1 }, { 33, K_HASH, -1 }, { 34, K_D, -1 },
  {  5, K_UP, -1 }, { 15, K_DOWN, -1 }, { 25, K_LEFT, -1 }, { 35, K_RIGHT, -1 },
  { 41, K_OK,    LED_MENU_OK },
  { SOFTKEY_1_TCA, K_SOFT1, LED_CONTROL_C1 },
  { SOFTKEY_2_TCA, K_SOFT2, LED_CONTROL_C2 },
  { SOFTKEY_3_TCA, K_SOFT3, LED_CONTROL_C3 },
  { SOFTKEY_4_TCA, K_SOFT4, LED_CONTROL_C4 },
  { 51, K_SPK,   LED_SPK_PHONE },
  { 52, K_VOLUP, LED_VOL_UP },
  { 53, K_VOLDN, LED_VOL_DOWN },
};
#define MAP_LEN (sizeof(map) / sizeof(map[0]))

static const char *const names[K_COUNT] = {
  "-", "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "*", "#", "A", "B", "C", "D",
  "SOFT1", "SOFT2", "SOFT3", "SOFT4", "SPK", "OK", "UP", "DOWN", "LEFT", "RIGHT", "VOL+", "VOL-"
};

static bool     s_ok;
static uint32_t s_t0;
static uint8_t  led_pressed[LED_SWITCH_COUNT];
static uint8_t  led_held[LED_SWITCH_COUNT];
static bool     led_dirty;

bool keys_init(void)
{
  s_ok = tca8418_init();
  s_t0 = sys_ms();
  return s_ok;
}

char key_char(uint8_t k)
{
  if (k >= K_0 && k <= K_9) return (char)('0' + (k - K_0));
  switch (k) {
    case K_STAR: return '*';
    case K_HASH: return '#';
    case K_A: return 'A';
    case K_B: return 'B';
    case K_C: return 'C';
    case K_D: return 'D';
    default: return 0;
  }
}

bool key_is_dialable(uint8_t k) { return (k >= K_0 && k <= K_9) || k == K_STAR || k == K_HASH; }

const char *key_name(uint8_t k) { return (k < K_COUNT) ? names[k] : "?"; }

static int8_t led_of(uint8_t k)
{
  for (unsigned i = 0; i < MAP_LEN; i++) if (map[i].key == k) return map[i].led;
  return -1;
}

void keys_led_hold(uint8_t k, bool on)
{
  int8_t led = led_of(k);
  if (led < 0) return;
  uint8_t v = on ? settings_key_led_value() : 0u;
  if (led_held[led] != v) { led_held[led] = v; led_dirty = true; }
}

static void led_update(void)
{
  if (!led_dirty) return;
  led_dirty = false;
  uint8_t lv[LED_SWITCH_COUNT];
  for (unsigned i = 0; i < LED_SWITCH_COUNT; i++) lv[i] = led_pressed[i] | led_held[i];
  lp5030_set_switch_leds(lv);
}

void keys_task(void)
{
  led_update();
  if (!s_ok) return;
  uint32_t now = sys_ms();
  if ((now - s_t0) < KEY_POLL_MS) return;
  s_t0 = now;

  uint8_t tca; bool pressed;
  for (int n = 0; n < 10 && tca8418_get_event(&tca, &pressed); n++) {
    const keymap_t *m = 0;
    for (unsigned i = 0; i < MAP_LEN; i++) if (map[i].tca == tca) { m = &map[i]; break; }
    if (!m) {
      if (pressed) { rtt_puts("[key] unmapped TCA key #"); char b[4]; u32_to_str(b, tca); rtt_puts(b); rtt_puts("\r\n"); }
      continue;
    }
    if (m->led >= 0) { led_pressed[m->led] = pressed ? settings_key_led_value() : 0u; led_dirty = true; }
    if (pressed) { rtt_puts("[key] "); rtt_puts(names[m->key]); rtt_puts("\r\n"); }
    ev_post(pressed ? EV_KEY_DOWN : EV_KEY_UP, m->key, 0);
  }
  led_update();
}
