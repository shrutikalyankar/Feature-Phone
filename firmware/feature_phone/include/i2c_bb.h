#ifndef I2C_BB_H
#define I2C_BB_H
#include <stdbool.h>
#include <stdint.h>

/* Bit-banged I2C master on MCU_I2C0:  SDA = PB00 (pin 21), SCL = PB01 (pin 20).
 * Shared by the LP5030 (0x30) and the TCA8418 (0x34).  ~200 kHz. */
void i2c_bb_init(void);

/* write n bytes starting at register reg; true if every byte was ACKed */
bool i2c_bb_write(uint8_t addr7, uint8_t reg, const uint8_t *data, uint8_t n);

/* read n bytes starting at register reg (repeated-start read) */
bool i2c_bb_read(uint8_t addr7, uint8_t reg, uint8_t *buf, uint8_t n);

#endif
