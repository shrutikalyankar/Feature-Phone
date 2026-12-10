#ifndef AUDIO_H
#define AUDIO_H
#include <stdbool.h>
#include <stdint.h>

/* Voice path: SIM7600 PCM <-> NAU8810 codec (U9) <-> earpiece / speaker / mic.
 *
 * Who talks to the codec: only the MODEM. The NAU8810's SCLK/SDIO (U9 pins 11/12) are wired through R92/R93 to the
 * modem's I2C pins 55/56 (pulled up to 1V8_MODEM by R27/R28), NOT to the MCU. The SIM7600 sets the codec up itself
 * when a call starts (it supports the NAU8810 by default), and the MCU can reach the codec's registers only by asking
 * the modem: AT+CWIIC (write) and AT+CRIIC (read), device address 0x34 (= 7-bit 0x1A, written as 8-bit).
 *
 * NAU8810 control frame: 7-bit register number R and a 9-bit value V travel as two bytes:
 *     byte 0 = (R << 1) | (V >> 8)      byte 1 = V & 0xFF
 * so on the modem  AT+CWIIC=0x34,<byte 0>,<byte 1>,1   and   AT+CRIIC=0x34,<byte 0>,2.
 * (SIMCom's own example: PGAGAIN register 0x2D -> AT+CWIIC=0x34,0x5A,0x..,1.)
 *
 * PCM_SEL (PC06) drives the TMUX1574 U8: low = modem PCM on the codec (what we want), high = MCU I2S pins instead.
 * The MCU I2S route cannot configure the codec (no I2C from the MCU), so this firmware keeps PCM_SEL low.        */

#define NAU8810_I2C_ADDR8   0x34u     /* 0x1A << 1, as the modem's AT+CWIIC/CRIIC expect it */

/* NAU8810 registers used here (9-bit values) */
#define NAU_REG_PGAGAIN     0x2Du     /* [5:0] mic PGA gain, reset 0x010 = 0 dB, 0x3F = +35.25 dB */
#define NAU_REG_SPKGAIN     0x36u     /* [5:0] speaker volume, reset 0x039 = 0 dB */
#define NAU_REG_BOOST       0x31u     /* bit 3 MOUTBST (1.5 x VREF), bit 2 SPKBST, bit 1 TSEN (keep set) */

void        audio_init(void);                  /* PC06 low = modem PCM on the codec; call once at start */
bool        audio_route_is_modem(void);
const char *audio_write_cmd(uint8_t reg, uint16_t val);   /* "AT+CWIIC=0x34,0x5A,0x10,1" (pointer valid until next call) */
const char *audio_read_cmd(uint8_t reg);                   /* "AT+CRIIC=0x34,0x5A,2" */

#endif
