/*
 * modem_hw_efr32.c - EFR32BG24 GPIO implementation of modem_hw.h.
 * Pins from Feature_Phone.pdf, sheet 5 (MCU), U6 EFR32BG24B110F1536IM48:
 *   pin 48 PD00 = MODEM_PWR,  pin 47 PD01 = MODEM_PG,
 *   pin 34 PA06 = MODEM_PWRKEY, pin 35 PA07 = MODEM_RST
 */
#include "modem_hw.h"
#include "em_device.h"
#include "em_cmu.h"
#include "em_gpio.h"

#define MODEM_PWR_PORT     gpioPortD
#define MODEM_PWR_PIN      0
#define MODEM_PG_PORT      gpioPortD
#define MODEM_PG_PIN       1
#define MODEM_PWRKEY_PORT  gpioPortA
#define MODEM_PWRKEY_PIN   6
#define MODEM_RST_PORT     gpioPortA
#define MODEM_RST_PIN      7

static void cycle_counter_init(void)
{
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->CYCCNT = 0;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

void modem_hw_init(void)
{
  CMU_ClockEnable(cmuClock_GPIO, true);
  cycle_counter_init();

  /* Idle levels first: PWRKEY/RESET low (transistors off), regulator disabled. */
  GPIO_PinModeSet(MODEM_PWRKEY_PORT, MODEM_PWRKEY_PIN, gpioModePushPull, 0);
  GPIO_PinModeSet(MODEM_RST_PORT,    MODEM_RST_PIN,    gpioModePushPull, 0);
  GPIO_PinModeSet(MODEM_PWR_PORT,    MODEM_PWR_PIN,    gpioModePushPull, 0);
  /* PG is open drain with a 100k pull-up on the board: plain input. */
  GPIO_PinModeSet(MODEM_PG_PORT,     MODEM_PG_PIN,     gpioModeInput, 0);
}

void modem_hw_set_pwr_en(bool on)
{
  if (on) GPIO_PinOutSet(MODEM_PWR_PORT, MODEM_PWR_PIN);
  else    GPIO_PinOutClear(MODEM_PWR_PORT, MODEM_PWR_PIN);
}

bool modem_hw_pg(void)
{
  return GPIO_PinInGet(MODEM_PG_PORT, MODEM_PG_PIN) != 0;
}

void modem_hw_set_pwrkey(bool pressed)
{
  if (pressed) GPIO_PinOutSet(MODEM_PWRKEY_PORT, MODEM_PWRKEY_PIN);
  else         GPIO_PinOutClear(MODEM_PWRKEY_PORT, MODEM_PWRKEY_PIN);
}

void modem_hw_set_reset(bool asserted)
{
  if (asserted) GPIO_PinOutSet(MODEM_RST_PORT, MODEM_RST_PIN);
  else          GPIO_PinOutClear(MODEM_RST_PORT, MODEM_RST_PIN);
}

/* Busy-wait on the DWT cycle counter; independent of any sleep/timer component. */
void modem_hw_delay_ms(uint32_t ms)
{
  uint32_t cycles_per_ms = SystemCoreClockGet() / 1000u;
  while (ms--) {
    uint32_t start = DWT->CYCCNT;
    while ((uint32_t)(DWT->CYCCNT - start) < cycles_per_ms) { }
  }
}
