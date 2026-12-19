#include "audio.h"
#include "em_gpio.h"

#define PCM_SEL_PORT gpioPortC
#define PCM_SEL_PIN  6u

static bool s_modem = true;

void audio_init(void)
{
  GPIO_PinModeSet(PCM_SEL_PORT, PCM_SEL_PIN, gpioModePushPull, 0);   /* low: S1A..S4A (modem PCM) -> codec */
  s_modem = true;
}

bool audio_route_is_modem(void) { return s_modem; }

static char *put_hex(char *p, uint32_t v)
{
  static const char hx[] = "0123456789ABCDEF";
  *p++ = '0'; *p++ = 'x';
  *p++ = hx[(v >> 4) & 0xFu]; *p++ = hx[v & 0xFu];
  return p;
}

static char *put_str(char *p, const char *s) { while (*s) *p++ = *s++; return p; }

const char *audio_write_cmd(uint8_t reg, uint16_t val)
{
  static char b[40];
  char *p = put_str(b, "AT+CWIIC=");
  p = put_hex(p, NAU8810_I2C_ADDR8); *p++ = ',';
  p = put_hex(p, (uint32_t)(((reg & 0x7Fu) << 1) | ((val >> 8) & 1u))); *p++ = ',';
  p = put_hex(p, val & 0xFFu);
  p = put_str(p, ",1");
  *p = 0;
  return b;
}

const char *audio_read_cmd(uint8_t reg)
{
  static char b[32];
  char *p = put_str(b, "AT+CRIIC=");
  p = put_hex(p, NAU8810_I2C_ADDR8); *p++ = ',';
  p = put_hex(p, (uint32_t)((reg & 0x7Fu) << 1));
  p = put_str(p, ",2");
  *p = 0;
  return b;
}
