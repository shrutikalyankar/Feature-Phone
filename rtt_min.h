#ifndef RTT_MIN_H
#define RTT_MIN_H
#include <stdbool.h>
#include <stdint.h>

/* Tiny SEGGER-RTT-compatible terminal (channel 0), no SDK component needed.
 * Open it from Simplicity Commander -> RTT tab (or SEGGER RTT Viewer). */
void rtt_init(void);
void rtt_putc(uint8_t c);
void rtt_puts(const char *s);
bool rtt_getc(uint8_t *c);      /* false if the PC has typed nothing */

/* binary channel 1 - only active when rtt_min.c is built with RTT_BIN_DOWN_SIZE (streaming loader) */
uint32_t rtt_bin_avail(void);
uint32_t rtt_bin_read(uint8_t *dst, uint32_t max);   /* returns bytes copied (0 if none) */
void     rtt_bin_write(const uint8_t *src, uint32_t n);

#endif
