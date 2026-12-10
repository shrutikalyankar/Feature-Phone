#ifndef KEYS_H
#define KEYS_H
#include <stdbool.h>
#include <stdint.h>

/* Logical keys. The TCA8418 key numbers (row*10 + col + 1) are mapped in keys.c. */
typedef enum {
  K_NONE = 0,
  K_0, K_1, K_2, K_3, K_4, K_5, K_6, K_7, K_8, K_9,
  K_STAR, K_HASH, K_A, K_B, K_C, K_D,
  K_SOFT1, K_SOFT2, K_SOFT3, K_SOFT4,       /* CONTROL_C1..C4, the soft keys beside the screen */
  K_SPK,                                    /* SPK_PHONE */
  K_OK, K_UP, K_DOWN, K_LEFT, K_RIGHT,      /* MENU_OK and the arrows */
  K_VOLUP, K_VOLDN,
  K_COUNT
} keycode_t;

bool        keys_init(void);                 /* needs i2c_bb_init(); false = TCA8418 did not answer */
void        keys_task(void);                 /* polls the keypad, posts EV_KEY_DOWN / EV_KEY_UP */
char        key_char(uint8_t k);             /* '0'..'9', '*', '#', 'A'..'D', or 0 */
bool        key_is_dialable(uint8_t k);      /* digits, * and # */
const char *key_name(uint8_t k);

/* LEDs inside the illuminated keys. While a key is held its LED is lit; keys_led_hold() keeps one lit on purpose
 * (for example the speaker key during a speaker-phone call). */
void        keys_led_hold(uint8_t k, bool on);

#endif
