#ifndef SETTINGS_H
#define SETTINGS_H
#include <stdbool.h>
#include <stdint.h>

/* User settings, kept in one sector of the SD NAND (SETTINGS_LBA, below the asset pack, so streaming a new pack does not erase them).
 * A missing or damaged record just means "use the defaults from config.h". The record is written 3 s after the last change
 * (and when the Settings page is left), never on every key press. */
#define SETTINGS_LBA        2040u
#define BRIGHTNESS_MIN      8u       /* backlight duty, 0..128 */
#define BRIGHTNESS_MAX      128u
#define BRIGHTNESS_STEP     8u
#define VOLUME_MAX          5u
#define KEY_LED_LEVELS      4u       /* 0 off, 1 low, 2 medium, 3 high */

typedef struct {
  uint8_t brightness;                /* BRIGHTNESS_MIN..BRIGHTNESS_MAX */
  uint8_t volume;                    /* call volume at start-up, 0..VOLUME_MAX */
  uint8_t speaker;                   /* 1 = Answer / Call soft key uses the speaker phone, 0 = handset */
  uint8_t clock24;                   /* 1 = 24-hour clock */
  uint8_t key_led;                   /* 0..KEY_LED_LEVELS-1 */
  uint8_t ble_on;                    /* 1 = Bluetooth advertising at start-up */
} settings_t;

void              settings_load(bool card_ok);   /* call once after sd_init(); card_ok false = defaults, nothing is saved */
const settings_t *settings(void);
settings_t       *settings_edit(void);           /* change fields through this, then call settings_changed() */
void              settings_changed(void);        /* starts the 3 s save timer */
void              settings_defaults(void);       /* back to config.h values (also starts the save timer) */
void              settings_task(void);           /* scheduler: saves when the timer expires */
void              settings_save_now(void);
uint8_t           settings_key_led_value(void);  /* LP5030 level for a lit key LED */

#endif
