#include "modem_power.h"
#include "modem_hw.h"

modem_dbg_t modem_dbg;

bool modem_power_on(void)
{
  /* 1. Everything idle first: PWRKEY and RESET not asserted. */
  modem_hw_init();
  modem_dbg.state = MODEM_STATE_OFF;
  modem_dbg.pg_seen = false;
  modem_dbg.pg_wait_ms = 0;
  modem_dbg.pwrkey_ms = 0;

  /* 2. Enable the 3.8 V rail (modem VBAT). */
  modem_hw_set_pwr_en(true);

  /* 3. Wait for power-good. */
  uint32_t waited = 0;
  while (!modem_hw_pg() && waited < MODEM_PG_TIMEOUT_MS) {
    modem_hw_delay_ms(1);
    waited++;
  }
  modem_dbg.pg_wait_ms = waited;
  modem_dbg.pg_seen = modem_hw_pg();
  if (!modem_dbg.pg_seen) {
    /* Don't push the power key into an unpowered modem; turn the rail back off. */
    modem_hw_set_pwr_en(false);
    modem_dbg.state = MODEM_STATE_PG_TIMEOUT;
    return false;
  }

  /* 4. Let VBAT and the bulk capacitors settle. */
  modem_hw_delay_ms(MODEM_VBAT_SETTLE_MS);

  /* 5. Press PWRKEY (Q1 pulls the modem pin to ground) and release. */
  modem_hw_set_pwrkey(true);
  modem_hw_delay_ms(MODEM_PWRKEY_PULSE_MS);
  modem_hw_set_pwrkey(false);
  modem_dbg.pwrkey_ms = MODEM_PWRKEY_PULSE_MS;

  modem_dbg.state = MODEM_STATE_BOOTING;
  return true;
}

void modem_reset_pulse(void)
{
  modem_hw_set_reset(true);
  modem_hw_delay_ms(MODEM_RESET_PULSE_MS);
  modem_hw_set_reset(false);
}

void modem_power_off(void)
{
  modem_hw_set_pwrkey(true);
  modem_hw_delay_ms(MODEM_POWEROFF_PULSE_MS);
  modem_hw_set_pwrkey(false);
  modem_hw_delay_ms(30000u);          /* let the modem finish shutting down */
  modem_hw_set_pwr_en(false);
  modem_dbg.state = MODEM_STATE_OFF;
}
