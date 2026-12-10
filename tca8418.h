#ifndef TCA8418_H
#define TCA8418_H
#include <stdbool.h>
#include <stdint.h>

/* TCA8418 keypad scanner (U10), 7-bit address 0x34, on the shared I2C bus.
 *
 * Wiring (schematic sheet 11):
 *   ROW0..ROW5, COL0..COL4  -> key matrix
 *   ROW6 = HANDSET_DETECT, ROW7 = HS_BS_MIC_SELECTOR   (plain GPIO inputs)
 *   COL5 = modem STATUS through Q3 (inverted: modem up -> COL5 low)
 *   COL6 = modem DTR through Q4 (left as input = DTR released)
 *   INT  -> KEY_INT_n (PA04), RESET tied high
 *
 * Key numbers reported by the chip are  row*10 + col + 1  (1..80). */
#define TCA8418_I2C_ADDR  0x34u

bool tca8418_init(void);                                   /* needs i2c_bb_init() first */

/* Pops one event from the chip's FIFO. false = nothing waiting (or I2C error). */
bool tca8418_get_event(uint8_t *key, bool *pressed);

/* Reads the modem STATUS line via COL5. *up = true when the modem reports it is on. */
bool tca8418_modem_status(bool *up);

#endif
