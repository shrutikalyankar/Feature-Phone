#include "tca8418.h"
#include "i2c_bb.h"

#define REG_CFG          0x01u
#define REG_INT_STAT     0x02u
#define REG_KEY_LCK_EC   0x03u
#define REG_KEY_EVENT_A  0x04u
#define REG_GPIO_DAT_STAT2 0x15u
#define REG_KP_GPIO1     0x1Du
#define REG_KP_GPIO2     0x1Eu
#define REG_KP_GPIO3     0x1Fu

#define CFG_KE_IEN       0x01u   /* key events assert INT */
#define KP_ROWS_USED     0x3Fu   /* ROW0..ROW5 */
#define KP_COLS_USED     0x1Fu   /* COL0..COL4 */

static bool wr(uint8_t reg, uint8_t v) { return i2c_bb_write(TCA8418_I2C_ADDR, reg, &v, 1); }

bool tca8418_init(void)
{
  if (!wr(REG_KP_GPIO1, KP_ROWS_USED)) return false;     /* no ACK -> chip not there */
  wr(REG_KP_GPIO2, KP_COLS_USED);
  wr(REG_KP_GPIO3, 0x00u);
  wr(REG_CFG, CFG_KE_IEN);
  wr(REG_INT_STAT, 0x1Fu);                                /* clear any pending flags */
  return true;
}

bool tca8418_get_event(uint8_t *key, bool *pressed)
{
  uint8_t ec;
  if (!i2c_bb_read(TCA8418_I2C_ADDR, REG_KEY_LCK_EC, &ec, 1)) return false;
  uint8_t count = ec & 0x0Fu;
  if (count == 0u) return false;

  uint8_t e;
  if (!i2c_bb_read(TCA8418_I2C_ADDR, REG_KEY_EVENT_A, &e, 1)) return false;
  if (e == 0u) return false;

  *pressed = (e & 0x80u) != 0u;
  *key     = (uint8_t)(e & 0x7Fu);
  if (count == 1u) wr(REG_INT_STAT, 0x1Fu);               /* FIFO now empty */
  return true;
}

bool tca8418_modem_status(bool *up)
{
  uint8_t d;
  if (!i2c_bb_read(TCA8418_I2C_ADDR, REG_GPIO_DAT_STAT2, &d, 1)) return false;
  *up = ((d & 0x20u) == 0u);          /* COL5 low = STATUS high = modem on */
  return true;
}
