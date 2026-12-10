#include "sys_time.h"
#include "em_device.h"

static uint32_t t_last_cyc, t_rem_cyc, t_ms;

void sys_time_init(void)
{
  t_last_cyc = DWT->CYCCNT;
  t_rem_cyc = 0;
  t_ms = 0;
}

uint32_t sys_ms(void)
{
  uint32_t c = DWT->CYCCNT;
  t_rem_cyc += (c - t_last_cyc);
  t_last_cyc = c;
  uint32_t per_ms = SystemCoreClockGet() / 1000u;
  while (t_rem_cyc >= per_ms) { t_rem_cyc -= per_ms; t_ms++; }
  return t_ms;
}

void u32_to_str(char *dst, uint32_t v)
{
  char t[11]; int n = 0;
  do { t[n++] = (char)('0' + v % 10u); v /= 10u; } while (v);
  while (n) *dst++ = t[--n];
  *dst = 0;
}

void str_cat(char *dst, const char *s)
{
  while (*dst) dst++;
  while ((*dst++ = *s++)) { }
}

void str_cat_u(char *dst, uint32_t v)
{
  while (*dst) dst++;
  u32_to_str(dst, v);
}

void str_cat_2d(char *dst, uint32_t v)
{
  while (*dst) dst++;
  dst[0] = (char)('0' + (v / 10u) % 10u);
  dst[1] = (char)('0' + v % 10u);
  dst[2] = 0;
}
