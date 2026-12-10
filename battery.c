#include "battery.h"
#include "config.h"
#include "events.h"
#include "sys_time.h"
#include "rtt_min.h"
#include "em_device.h"
#include "em_cmu.h"
#include "em_gpio.h"

#if BATTERY_USE_IADC
#include "em_iadc.h"
#if !defined(_IADC_SCAN_PORTPOS_PADANA0)
#warning "This chip's em_iadc has no dedicated AIN0 pad input: battery measurement disabled"
#undef BATTERY_USE_IADC
#define BATTERY_USE_IADC 0
#endif
#endif

#define CHG_PORT gpioPortA
#define CHG_PIN  0u

static int8_t   s_pct = -1;
static uint16_t s_mv;
static bool     s_chg;
static uint32_t s_t0;
static uint32_t s_filt;                    /* filtered V_SENSE in mV x 16 */

/* Li-ion open-circuit voltage -> state of charge (typical curve) */
static const uint16_t curve_mv[]  = { 3300, 3450, 3550, 3650, 3700, 3750, 3800, 3870, 3950, 4050, 4150, 4200 };
static const uint8_t  curve_pct[] = {    0,    5,   10,   20,   30,   40,   50,   60,   70,   80,   92,  100 };

static int8_t mv_to_pct(uint32_t mv)
{
  const unsigned n = sizeof(curve_mv) / sizeof(curve_mv[0]);
  if (mv <= curve_mv[0]) return 0;
  if (mv >= curve_mv[n - 1]) return 100;
  for (unsigned i = 1; i < n; i++) {
    if (mv < curve_mv[i]) {
      uint32_t span = curve_mv[i] - curve_mv[i - 1];
      return (int8_t)(curve_pct[i - 1] + ((mv - curve_mv[i - 1]) * (uint32_t)(curve_pct[i] - curve_pct[i - 1])) / span);
    }
  }
  return 100;
}

#if BATTERY_USE_IADC
static void adc_init(void)
{
  CMU_ClockEnable(cmuClock_IADC0, true);
  CMU_ClockSelectSet(cmuClock_IADCCLK, cmuSelect_FSRCO);

  IADC_Init_t init = IADC_INIT_DEFAULT;
  IADC_AllConfigs_t cfg = IADC_ALLCONFIGS_DEFAULT;
  IADC_InitSingle_t single = IADC_INITSINGLE_DEFAULT;
  IADC_SingleInput_t input = IADC_SINGLEINPUT_DEFAULT;

  init.warmup = iadcWarmupNormal;
  init.srcClkPrescale = IADC_calcSrcClkPrescale(IADC0, 10000000, 0);
  cfg.configs[0].reference = iadcCfgReferenceVddx;          /* 3V3 rail as full scale */
  cfg.configs[0].vRef = 3300;
  cfg.configs[0].osrHighSpeed = iadcCfgOsrHighSpeed32x;
  cfg.configs[0].adcClkPrescale = IADC_calcAdcClkPrescale(IADC0, 1000000, 0, iadcCfgModeNormal, init.srcClkPrescale);

  input.posInput = iadcPosInputPadAna0;                      /* AIN0 pad = V_SENSE */
  input.negInput = iadcNegInputGnd;

  IADC_init(IADC0, &init, &cfg);
  IADC_initSingle(IADC0, &single, &input);
}

static uint32_t adc_read_mv(void)
{
  IADC_command(IADC0, iadcCmdStartSingle);
  for (int i = 0; i < 100000; i++) {
    if ((IADC0->STATUS & (_IADC_STATUS_CONVERTING_MASK | _IADC_STATUS_SINGLEFIFODV_MASK)) == IADC_STATUS_SINGLEFIFODV) break;
  }
  uint32_t raw = IADC_pullSingleFifoResult(IADC0).data & 0xFFFu;   /* 12-bit */
  return raw * 3300u / 4095u;
}
#endif

void battery_init(void)
{
  GPIO_PinModeSet(CHG_PORT, CHG_PIN, gpioModeInputPull, 1);   /* CHG is open drain: pull up */
#if BATTERY_USE_IADC
  adc_init();
  uint32_t mv = adc_read_mv();
  s_filt = mv * 16u;
#else
  rtt_puts("[battery] measurement disabled (BATTERY_USE_IADC 0)\r\n");
#endif
  s_t0 = sys_ms() - BATTERY_POLL_MS;
}

void battery_task(void)
{
  uint32_t now = sys_ms();
  if ((now - s_t0) < BATTERY_POLL_MS) return;
  s_t0 = now;

  bool chg = (GPIO_PinInGet(CHG_PORT, CHG_PIN) == 0u);
  int8_t pct = -1;
#if BATTERY_USE_IADC
  uint32_t sum = 0;
  for (int i = 0; i < 8; i++) sum += adc_read_mv();
  uint32_t vs = sum / 8u;
  s_filt = s_filt - s_filt / 4u + vs * 4u;                   /* mild smoothing (x16 scale) */
  uint32_t vbat = (s_filt / 16u) * BATTERY_DIVIDER_X1000 / 1000u;
  s_mv = (uint16_t)vbat;
  pct = (vbat < 2500u) ? -1 : mv_to_pct(vbat);               /* < 2.5 V: no battery or no reading */
#elif defined(BATTERY_FAKE_PERCENT)
  pct = BATTERY_FAKE_PERCENT;
#endif
  if (pct != s_pct || chg != s_chg) {
    bool first = (s_pct == -1 && pct >= 0);
    s_pct = pct; s_chg = chg;
    if (first || (now % 60000u) < BATTERY_POLL_MS) {
      rtt_puts("[battery] "); char b[12]; u32_to_str(b, s_mv); rtt_puts(b); rtt_puts(" mV, ");
      if (pct >= 0) { u32_to_str(b, (uint32_t)pct); rtt_puts(b); rtt_puts(" %"); } else rtt_puts("--");
      rtt_puts(chg ? ", charging\r\n" : "\r\n");
    }
    ev_post(EV_BATT, 0, 0);
  }
}

int8_t   battery_percent(void)  { return s_pct; }
uint16_t battery_mv(void)       { return s_mv; }
bool     battery_charging(void) { return s_chg; }
