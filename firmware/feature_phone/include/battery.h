#ifndef BATTERY_H
#define BATTERY_H
#include <stdbool.h>
#include <stdint.h>

/* Battery level from V_SENSE (VBAT / 2 through R118/R119) on the MCU's AIN0 pad, and the charging flag from
 * the BQ24074's CHG pin (USB_PMIC_CHG on PA00, low = charging). */
void     battery_init(void);
void     battery_task(void);               /* reads every BATTERY_POLL_MS, posts EV_BATT on a change */
int8_t   battery_percent(void);            /* 0..100, or -1 if not measured */
uint16_t battery_mv(void);                 /* battery voltage in mV, 0 if not measured */
bool     battery_charging(void);

#endif
