#include "i2c_bb.h"
#include "em_device.h"
#include "em_cmu.h"
#include "em_gpio.h"

#define SDA_PORT gpioPortB
#define SDA_PIN  0
#define SCL_PORT gpioPortB
#define SCL_PIN  1

static uint32_t half_cycles;

static void dly(void)
{
  uint32_t s = DWT->CYCCNT;
  while ((DWT->CYCCNT - s) < half_cycles) { }
}

static void sda_release(void) { GPIO_PinOutSet(SDA_PORT, SDA_PIN); }
static void sda_low(void)     { GPIO_PinOutClear(SDA_PORT, SDA_PIN); }
static void scl_low(void)     { GPIO_PinOutClear(SCL_PORT, SCL_PIN); }
static void scl_release(void)
{
  GPIO_PinOutSet(SCL_PORT, SCL_PIN);
  for (uint32_t i = 0; i < 20000u && !GPIO_PinInGet(SCL_PORT, SCL_PIN); i++) { }  /* clock stretch */
}

static void start(void)   /* works for START and repeated START */
{
  sda_release(); dly();
  scl_release(); dly();
  sda_low();     dly();
  scl_low();     dly();
}

static void stop(void)
{
  sda_low();     dly();
  scl_release(); dly();
  sda_release(); dly();
}

static bool write_byte(uint8_t b)   /* true if ACKed */
{
  for (int i = 7; i >= 0; i--) {
    if (b & (1u << i)) sda_release(); else sda_low();
    dly();
    scl_release(); dly();
    scl_low();     dly();
  }
  sda_release(); dly();
  scl_release(); dly();
  bool ack = (GPIO_PinInGet(SDA_PORT, SDA_PIN) == 0);
  scl_low();     dly();
  return ack;
}

static uint8_t read_byte(bool ack)
{
  uint8_t v = 0;
  sda_release();
  for (int i = 0; i < 8; i++) {
    dly();
    scl_release(); dly();
    v = (uint8_t)((v << 1) | (GPIO_PinInGet(SDA_PORT, SDA_PIN) ? 1u : 0u));
    scl_low();
  }
  if (ack) sda_low(); else sda_release();
  dly();
  scl_release(); dly();
  scl_low();     dly();
  sda_release();
  return v;
}

void i2c_bb_init(void)
{
  CMU_ClockEnable(cmuClock_GPIO, true);
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
  half_cycles = SystemCoreClockGet() / 400000u;     /* ~2.5 us half period */
  if (half_cycles < 4u) half_cycles = 4u;

  GPIO_PinModeSet(SDA_PORT, SDA_PIN, gpioModeWiredAnd, 1);   /* open drain, board has 2.2k pull-ups */
  GPIO_PinModeSet(SCL_PORT, SCL_PIN, gpioModeWiredAnd, 1);

  sda_release();                                     /* free a stuck slave: 9 clocks + STOP */
  for (int i = 0; i < 9; i++) { scl_low(); dly(); scl_release(); dly(); }
  stop();
}

bool i2c_bb_write(uint8_t addr7, uint8_t reg, const uint8_t *data, uint8_t n)
{
  start();
  bool ok = write_byte((uint8_t)(addr7 << 1));
  if (ok) ok = write_byte(reg);
  for (uint8_t i = 0; ok && i < n; i++) ok = write_byte(data[i]);
  stop();
  return ok;
}

bool i2c_bb_read(uint8_t addr7, uint8_t reg, uint8_t *buf, uint8_t n)
{
  start();
  bool ok = write_byte((uint8_t)(addr7 << 1));
  if (ok) ok = write_byte(reg);
  if (ok) {
    start();                                         /* repeated START */
    ok = write_byte((uint8_t)((addr7 << 1) | 1u));
    for (uint8_t i = 0; ok && i < n; i++) buf[i] = read_byte(i + 1u < n);
  }
  stop();
  return ok;
}
