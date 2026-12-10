/*
 * modem_power.h - turn the SIM7600NA-H on from the EFR32BG24.
 *
 * Board facts (Feature_Phone.pdf, sheets 1, 4 and 5):
 *   MODEM_PWR    PD00  -> EN of U2 (TPS63802, 3.8 V = modem VBAT). 100k pull-down, so OFF by default.
 *   MODEM_PG     PD01  <- PG of U2 (open drain, 100k pull-up to 3V3). High = 3.8 V is good.
 *   MODEM_PWRKEY PA06  -> R90 -> R18 4.7k -> base of Q1 (MMBT3904); Q1 collector = modem PWRKEY.
 *   MODEM_RST    PA07  -> R91 -> R21 4.7k -> base of Q2 (MMBT3904); Q2 collector = modem RESET.
 *   Because of the transistors both control lines are ACTIVE HIGH at the MCU:
 *   GPIO high = the modem pin is pulled to ground.
 *
 * SIM7600NA-H hardware design V1.04, section 3.2:
 *   power on : PWRKEY low for Ton >= 100 ms (typ 500 ms), then release.
 *   UART ready ~13-14 s after the pulse, STATUS pin high ~15-16 s after.
 *   reset    : RESET low for 100-500 ms (typ 200 ms). Emergency use only.
 *   power off: PWRKEY low for ~2.5 s, or AT+CPOF.  VBAT must be 3.4 V-4.2 V.
 */
#ifndef MODEM_POWER_H
#define MODEM_POWER_H

#include <stdbool.h>
#include <stdint.h>

#define MODEM_PG_TIMEOUT_MS      200u   /* U2 soft start is a few ms; fail if PG is still low   */
#define MODEM_VBAT_SETTLE_MS     500u   /* let the 4 x 100 uF bulk caps charge before PWRKEY     */
#define MODEM_PWRKEY_PULSE_MS    500u   /* typical Ton from the datasheet (minimum is 100 ms)    */
#define MODEM_RESET_PULSE_MS     200u   /* typical Treset                                        */
#define MODEM_POWEROFF_PULSE_MS 2500u   /* typical Toff                                          */

typedef enum {
  MODEM_STATE_OFF = 0,        /* regulator disabled, lines idle                         */
  MODEM_STATE_PG_TIMEOUT,     /* regulator enabled but PG never went high: NOT powered on */
  MODEM_STATE_BOOTING,        /* PWRKEY pulse done; modem needs ~16 s to be ready        */
} modem_state_t;

/* Values to watch in the Simplicity Studio debugger (Expressions view). */
typedef struct {
  volatile modem_state_t state;
  volatile uint32_t      pg_wait_ms;     /* how long PG took, ms                      */
  volatile bool          pg_seen;
  volatile uint32_t      pwrkey_ms;      /* length of the PWRKEY pulse that was sent  */
} modem_dbg_t;

extern modem_dbg_t modem_dbg;

/* Full power-on sequence. Returns true if the PWRKEY pulse was sent,
 * false if the 3.8 V rail never reported good (PWRKEY is NOT pulsed then). */
bool modem_power_on(void);

/* Emergency reset pulse on RESET. Not called by the bring-up app. */
void modem_reset_pulse(void);

/* Power off with a long PWRKEY pulse, then drop the regulator after 30 s.
 * Normally prefer AT+CPOF first. Not called by the bring-up app. */
void modem_power_off(void);

#endif
