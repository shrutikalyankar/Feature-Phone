/*
 * modem_hw.h - the four modem control lines, as the power sequencer sees them.
 * Implemented for the EFR32 in modem_hw_efr32.c and for the host test in test/.
 */
#ifndef MODEM_HW_H
#define MODEM_HW_H

#include <stdbool.h>
#include <stdint.h>

void modem_hw_init(void);                 /* all outputs inactive (everything OFF) */
void modem_hw_set_pwr_en(bool on);        /* MODEM_PWR  : enable of the 3.8 V buck-boost (U2) */
bool modem_hw_pg(void);                   /* MODEM_PG   : power-good of U2, true = good        */
void modem_hw_set_pwrkey(bool pressed);   /* MODEM_PWRKEY: true = modem PWRKEY pulled low      */
void modem_hw_set_reset(bool asserted);   /* MODEM_RST  : true = modem RESET pulled low        */
void modem_hw_delay_ms(uint32_t ms);

#endif
