#include "lp5030.h"
#include "i2c_bb.h"

#define REG_DEVICE_CONFIG0   0x00u   /* bit6 Chip_EN */
#define REG_DEVICE_CONFIG1   0x01u   /* reset 0x3C */
#define REG_LED_CONFIG0      0x02u
#define REG_OUT0_COLOR       0x14u   /* OUTn_COLOR = 0x14 + n */
#define SWITCH_FIRST_OUT     20u

bool lp5030_init(void)
{
  uint8_t chip_en = 0x40u;
  if (!i2c_bb_write(LP5030_I2C_ADDR, REG_DEVICE_CONFIG0, &chip_en, 1)) return false;
  uint8_t cfg1 = 0x3Cu;
  i2c_bb_write(LP5030_I2C_ADDR, REG_DEVICE_CONFIG1, &cfg1, 1);
  uint8_t cfg0 = 0x00u;
  i2c_bb_write(LP5030_I2C_ADDR, REG_LED_CONFIG0, &cfg0, 1);
  uint8_t off[LED_SWITCH_COUNT] = {0};
  return lp5030_set_switch_leds(off);
}

bool lp5030_set_switch_leds(const uint8_t level[LED_SWITCH_COUNT])
{
  return i2c_bb_write(LP5030_I2C_ADDR, (uint8_t)(REG_OUT0_COLOR + SWITCH_FIRST_OUT), level, LED_SWITCH_COUNT);
}

bool lp5030_set_out(uint8_t out, uint8_t level)
{
  return i2c_bb_write(LP5030_I2C_ADDR, (uint8_t)(REG_OUT0_COLOR + out), &level, 1);
}
