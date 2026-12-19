#include "rtt_min.h"
#include <string.h>
#include "em_device.h"

#define UP_SIZE   1024u
#define DOWN_SIZE 64u

/* Optional second (binary) channel for streaming data from the PC.
 * Off by default. The streaming loader defines RTT_BIN_DOWN_SIZE (e.g. 4096u) before this point. */
#ifndef RTT_BIN_DOWN_SIZE
#define RTT_BIN_DOWN_SIZE 0u
#endif
#ifndef RTT_BIN_UP_SIZE
#define RTT_BIN_UP_SIZE 256u
#endif
#define RTT_NCH (RTT_BIN_DOWN_SIZE ? 2 : 1)     /* array sizes must equal MaxNum*Buffers for the host tools */

typedef struct {
  const char *sName;
  char *pBuffer;
  unsigned SizeOfBuffer;
  volatile unsigned WrOff;
  volatile unsigned RdOff;
  unsigned Flags;
} rtt_buf_t;

typedef struct {
  char acID[16];
  int MaxNumUpBuffers;
  int MaxNumDownBuffers;
  rtt_buf_t aUp[RTT_NCH];
  rtt_buf_t aDown[RTT_NCH];
} rtt_cb_t;

static char up_buf[UP_SIZE];
static char down_buf[DOWN_SIZE];
#if RTT_BIN_DOWN_SIZE
static char bin_up_buf[RTT_BIN_UP_SIZE];
static char bin_down_buf[RTT_BIN_DOWN_SIZE];
#endif
rtt_cb_t _SEGGER_RTT __attribute__((used));

void rtt_init(void)
{
  memset(&_SEGGER_RTT, 0, sizeof(_SEGGER_RTT));
  _SEGGER_RTT.MaxNumUpBuffers = RTT_NCH;
  _SEGGER_RTT.MaxNumDownBuffers = RTT_NCH;
  _SEGGER_RTT.aUp[0].sName = "Terminal";
  _SEGGER_RTT.aUp[0].pBuffer = up_buf;
  _SEGGER_RTT.aUp[0].SizeOfBuffer = UP_SIZE;
  _SEGGER_RTT.aDown[0].sName = "Terminal";
  _SEGGER_RTT.aDown[0].pBuffer = down_buf;
  _SEGGER_RTT.aDown[0].SizeOfBuffer = DOWN_SIZE;
#if RTT_BIN_DOWN_SIZE
  _SEGGER_RTT.aUp[1].sName = "Binary";
  _SEGGER_RTT.aUp[1].pBuffer = bin_up_buf;
  _SEGGER_RTT.aUp[1].SizeOfBuffer = RTT_BIN_UP_SIZE;
  _SEGGER_RTT.aDown[1].sName = "Binary";
  _SEGGER_RTT.aDown[1].pBuffer = bin_down_buf;
  _SEGGER_RTT.aDown[1].SizeOfBuffer = RTT_BIN_DOWN_SIZE;
#endif
  /* write the ID last so a host never sees a half-built control block */
  strcpy(&_SEGGER_RTT.acID[7], "RTT");
  __DMB();
  strcpy(_SEGGER_RTT.acID, "SEGGER");
  _SEGGER_RTT.acID[6] = ' ';
}

void rtt_putc(uint8_t c)
{
  rtt_buf_t *b = &_SEGGER_RTT.aUp[0];
  unsigned wr = b->WrOff;
  unsigned next = (wr + 1u) % b->SizeOfBuffer;
  if (next == b->RdOff) return;          /* full: drop (host not reading) */
  b->pBuffer[wr] = (char)c;
  __DMB();
  b->WrOff = next;
}

void rtt_puts(const char *s) { while (*s) rtt_putc((uint8_t)*s++); }

bool rtt_getc(uint8_t *c)
{
  rtt_buf_t *b = &_SEGGER_RTT.aDown[0];
  unsigned rd = b->RdOff;
  if (rd == b->WrOff) return false;
  *c = (uint8_t)b->pBuffer[rd];
  __DMB();
  b->RdOff = (rd + 1u) % b->SizeOfBuffer;
  return true;
}

/* ---- binary channel 1 (streaming loader only) ---- */
#if RTT_BIN_DOWN_SIZE
uint32_t rtt_bin_avail(void)
{
  rtt_buf_t *b = &_SEGGER_RTT.aDown[1];
  unsigned wr = b->WrOff, rd = b->RdOff;
  return (wr >= rd) ? (wr - rd) : (b->SizeOfBuffer - rd + wr);
}

uint32_t rtt_bin_read(uint8_t *dst, uint32_t max)
{
  rtt_buf_t *b = &_SEGGER_RTT.aDown[1];
  uint32_t n = 0;
  unsigned rd = b->RdOff;
  while (n < max && rd != b->WrOff) { dst[n++] = (uint8_t)b->pBuffer[rd]; rd = (rd + 1u) % b->SizeOfBuffer; }
  __DMB();
  b->RdOff = rd;
  return n;
}

void rtt_bin_write(const uint8_t *src, uint32_t n)
{
  rtt_buf_t *b = &_SEGGER_RTT.aUp[1];
  while (n--) {
    unsigned wr = b->WrOff, next = (wr + 1u) % b->SizeOfBuffer;
    if (next == b->RdOff) return;                 /* full: drop */
    b->pBuffer[wr] = (char)*src++;
    __DMB();
    b->WrOff = next;
  }
}
#else
uint32_t rtt_bin_avail(void) { return 0; }
uint32_t rtt_bin_read(uint8_t *dst, uint32_t max) { (void)dst; (void)max; return 0; }
void     rtt_bin_write(const uint8_t *src, uint32_t n) { (void)src; (void)n; }
#endif
