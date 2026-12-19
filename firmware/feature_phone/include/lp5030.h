#ifndef LP5030_H
#define LP5030_H
#include <stdbool.h>
#include <stdint.h>

/* LP5030 (U11): ADDR0 = ADDR1 = GND -> 7-bit address 0x30. EN tied to 3V3. */
#define LP5030_I2C_ADDR   0x30u

/* Switch-LED channels (schematic sheet 14): OUT20..OUT27 */
typedef enum {
  LED_SPK_PHONE = 0,   /* OUT20 */
  LED_CONTROL_C1,      /* OUT21 */
  LED_CONTROL_C2,      /* OUT22 */
  LED_CONTROL_C3,      /* OUT23 */
  LED_CONTROL_C4,      /* OUT24 */
  LED_MENU_OK,         /* OUT25 */
  LED_VOL_DOWN,        /* OUT26 */
  LED_VOL_UP,          /* OUT27 */
  LED_SWITCH_COUNT
} switch_led_t;

bool lp5030_init(void);                                    /* needs i2c_bb_init() first */
bool lp5030_set_switch_leds(const uint8_t level[LED_SWITCH_COUNT]);
bool lp5030_set_out(uint8_t out, uint8_t level);           /* single output 0..29 */

#endif
