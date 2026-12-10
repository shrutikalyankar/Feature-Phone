#ifndef SYS_TIME_H
#define SYS_TIME_H
#include <stdint.h>

/* Millisecond time since power-up, from the DWT cycle counter (enabled by i2c_bb_init()).
 * Must be called at least once every ~50 s (the main loop does). */
void     sys_time_init(void);
uint32_t sys_ms(void);

/* small text helpers used all over the UI and logs */
void u32_to_str(char *dst, uint32_t v);           /* decimal, 0-terminated */
void str_cat(char *dst, const char *s);
void str_cat_u(char *dst, uint32_t v);
void str_cat_2d(char *dst, uint32_t v);           /* two digits with a leading zero */

#endif
