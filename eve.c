#include <string.h>
#include "em_device.h"
#include "eve.h"
#include "spi_bus.h"

/* ---- BT815 memory map (addresses verified against Bridgetek EveApps EVE_GpuDefs.h) ---- */
#define ROM_CHIPID        0x0C0000UL
#define RAM_DL            0x300000UL
#define RAM_CMD           0x308000UL
#define REG_ID            0x302000UL
#define REG_FRAMES        0x302004UL
#define REG_CPURESET      0x302020UL
#define REG_HCYCLE        0x30202CUL
#define REG_HOFFSET       0x302030UL
#define REG_HSIZE         0x302034UL
#define REG_HSYNC0        0x302038UL
#define REG_HSYNC1        0x30203CUL
#define REG_VCYCLE        0x302040UL
#define REG_VOFFSET       0x302044UL
#define REG_VSIZE         0x302048UL
#define REG_VSYNC0        0x30204CUL
#define REG_VSYNC1        0x302050UL
#define REG_DLSWAP        0x302054UL
#define REG_ROTATE        0x302058UL
#define REG_OUTBITS       0x30205CUL
#define REG_DITHER        0x302060UL
#define REG_SWIZZLE       0x302064UL
#define REG_CSPREAD       0x302068UL
#define REG_PCLK_POL      0x30206CUL
#define REG_PCLK          0x302070UL
#define REG_GPIOX_DIR     0x302098UL
#define REG_GPIOX         0x30209CUL
#define REG_PWM_HZ        0x3020D0UL
#define REG_PWM_DUTY      0x3020D4UL
#define REG_CMD_READ      0x3020F8UL
#define REG_CMD_WRITE     0x3020FCUL

#define CMD_DLSTART       0xFFFFFF00UL
#define CMD_SWAP          0xFFFFFF01UL
#define CMD_GRADIENT      0xFFFFFF0BUL
#define CMD_TEXT          0xFFFFFF0CUL
#define CMD_ROMFONT       0xFFFFFF3FUL

#define HC_ACTIVE         0x00u
#define HC_CLKEXT         0x44u

static bool     s_crystal;
static uint32_t s_chip_id;
static uint16_t s_wp;                 /* coprocessor FIFO write pointer (bytes, 0..4095) */

/* ---------- blocking delay on the DWT cycle counter (enabled by i2c_bb_init) ---------- */
static void delay_ms(uint32_t ms)
{
  uint32_t ticks = (SystemCoreClockGet() / 1000u) * ms;
  uint32_t t0 = DWT->CYCCNT;
  while ((DWT->CYCCNT - t0) < ticks) { }
}

/* ---------- raw SPI transactions ---------- */
static void host_cmd(uint8_t cmd, uint8_t p1)
{
  spi_cs(true);
  spi_xfer(cmd); spi_xfer(p1); spi_xfer(0x00);
  spi_cs(false);
}

static void mem_addr_write(uint32_t a)
{
  spi_xfer((uint8_t)(0x80u | ((a >> 16) & 0x3Fu)));
  spi_xfer((uint8_t)(a >> 8));
  spi_xfer((uint8_t)a);
}

static void mem_write(uint32_t a, const uint8_t *d, uint32_t n)
{
  spi_cs(true);
  mem_addr_write(a);
  spi_write_buf(d, n);
  spi_cs(false);
}

static void mem_read(uint32_t a, uint8_t *d, uint32_t n)
{
  spi_cs(true);
  spi_xfer((uint8_t)((a >> 16) & 0x3Fu));
  spi_xfer((uint8_t)(a >> 8));
  spi_xfer((uint8_t)a);
  spi_xfer(0x00);                                  /* dummy byte */
  spi_read_buf(d, n);
  spi_cs(false);
}

void eve_ram_read(uint32_t a, uint8_t *d, uint32_t n) { mem_read(a, d, n); }

uint32_t eve_rd32(uint32_t a) { uint8_t b[4]; mem_read(a, b, 4); return (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24); }
uint16_t eve_rd16(uint32_t a) { uint8_t b[2]; mem_read(a, b, 2); return (uint16_t)(b[0] | (b[1] << 8)); }
uint8_t  eve_rd8 (uint32_t a) { uint8_t b; mem_read(a, &b, 1); return b; }
void eve_wr32(uint32_t a, uint32_t v) { uint8_t b[4] = { (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24) }; mem_write(a, b, 4); }
void eve_wr16(uint32_t a, uint16_t v) { uint8_t b[2] = { (uint8_t)v, (uint8_t)(v >> 8) }; mem_write(a, b, 2); }
void eve_wr8 (uint32_t a, uint8_t v)  { mem_write(a, &v, 1); }

void eve_ram_write(uint32_t a, const uint8_t *d, uint32_t n) { mem_write(a, d, n); }

uint32_t eve_chip_id(void)      { return s_chip_id; }
bool     eve_used_crystal(void) { return s_crystal; }
uint32_t eve_frames(void)       { return eve_rd32(REG_FRAMES); }

void eve_set_backlight(uint8_t duty)
{
  if (duty > 128u) duty = 128u;
  eve_wr8(REG_PWM_DUTY, duty);
}

/* ---------- bring-up ---------- */

/* power-cycle the chip and wake it up; true if REG_ID reads 0x7C and the engines are ready */
static eve_status_t wake(bool use_crystal)
{
  disp_pd(false); delay_ms(20);                    /* PD_N low  */
  disp_pd(true);  delay_ms(20);                    /* PD_N high */
  if (use_crystal) host_cmd(HC_CLKEXT, 0);         /* clock from Y2 (12 MHz) */
  host_cmd(HC_ACTIVE, 0);                          /* wake up, PLL to 72 MHz (BT815 default) */
  delay_ms(40);

  bool id_ok = false;
  for (int i = 0; i < 100; i++) {                  /* up to ~400 ms */
    if (eve_rd8(REG_ID) == 0x7Cu) { id_ok = true; break; }
    delay_ms(4);
  }
  if (!id_ok) return EVE_ERR_NO_ID;

  bool cpu_ok = false;
  for (int i = 0; i < 100; i++) {
    if (eve_rd8(REG_CPURESET) == 0x00u) { cpu_ok = true; break; }
    delay_ms(4);
  }
  return cpu_ok ? EVE_OK : EVE_ERR_NO_CPU;
}

eve_status_t eve_init(void)
{
  spi_bus_init();
  s_wp = 0;

  s_crystal = true;
  eve_status_t st = wake(true);
  if (st != EVE_OK) {                              /* crystal not running? try the internal oscillator */
    s_crystal = false;
    st = wake(false);
  }
  if (st != EVE_OK) return st;

  s_chip_id = eve_rd32(ROM_CHIPID);

  /* keep the backlight off until there is a valid picture (panel wants video before backlight) */
  eve_wr16(REG_PWM_HZ, 10000);                     /* TPS61169 wants 5..100 kHz on CTRL */
  eve_wr8(REG_PWM_DUTY, 0);

  /* panel timing */
  eve_wr16(REG_HSIZE,   EVE_W);
  eve_wr16(REG_HCYCLE,  LCD_HCYCLE);
  eve_wr16(REG_HOFFSET, LCD_HOFFSET);
  eve_wr16(REG_HSYNC0,  LCD_HSYNC0);
  eve_wr16(REG_HSYNC1,  LCD_HSYNC1);
  eve_wr16(REG_VSIZE,   EVE_H);
  eve_wr16(REG_VCYCLE,  LCD_VCYCLE);
  eve_wr16(REG_VOFFSET, LCD_VOFFSET);
  eve_wr16(REG_VSYNC0,  LCD_VSYNC0);
  eve_wr16(REG_VSYNC1,  LCD_VSYNC1);
  eve_wr8 (REG_SWIZZLE, LCD_SWIZZLE);
  eve_wr8 (REG_PCLK_POL, LCD_PCLK_POL);
  eve_wr8 (REG_CSPREAD, 0);
  eve_wr8 (REG_DITHER,  0);
  eve_wr16(REG_OUTBITS, 0);                        /* 0 = 8 bits per colour (panel is 24-bit RGB) */
  eve_wr8 (REG_ROTATE,  0);

  /* first frame: black */
  eve_wr32(RAM_DL + 0, EVE_CLEAR_COLOR_RGB(0, 0, 0));
  eve_wr32(RAM_DL + 4, EVE_CLEAR(1, 1, 1));
  eve_wr32(RAM_DL + 8, EVE_DISPLAY());
  eve_wr8 (REG_DLSWAP, 2);                         /* DLSWAP_FRAME */

  /* DISP pin (GPIOX bit 15) high = panel out of standby. Only that bit is touched. */
  eve_wr16(REG_GPIOX_DIR, (uint16_t)(eve_rd16(REG_GPIOX_DIR) | 0x8000u));
  eve_wr16(REG_GPIOX,     (uint16_t)(eve_rd16(REG_GPIOX)     | 0x8000u));

  eve_wr8(REG_PCLK, LCD_PCLK_DIV);                 /* writing a non-zero PCLK starts the video output */

  /* is video running? REG_FRAMES must count */
  uint32_t f0 = eve_frames();
  delay_ms(100);
  if (eve_frames() == f0) return EVE_ERR_NO_VIDEO;
  return EVE_OK;
}

/* ---------- coprocessor command list ---------- */
static uint8_t  s_buf[512];
static uint16_t s_len;

static bool fifo_free(uint16_t need)
{
  for (int i = 0; i < 400; i++) {                  /* ~400 ms max */
    uint16_t rp = eve_rd16(REG_CMD_READ) & 0xFFFu;
    if (rp == 0xFFFu) return false;                /* coprocessor fault */
    uint16_t used = (uint16_t)((s_wp - rp) & 0xFFFu);
    if ((4095u - used) >= need) return true;
    delay_ms(1);
  }
  return false;
}

static bool flush(void)
{
  if (!s_len) return true;
  if (!fifo_free(s_len)) { s_len = 0; return false; }
  uint16_t n1 = s_len, n2 = 0;
  if ((uint32_t)s_wp + n1 > 4096u) { n1 = (uint16_t)(4096u - s_wp); n2 = (uint16_t)(s_len - n1); }
  mem_write(RAM_CMD + s_wp, s_buf, n1);
  if (n2) mem_write(RAM_CMD, s_buf + n1, n2);
  s_wp = (uint16_t)((s_wp + s_len) & 0xFFFu);
  s_len = 0;
  eve_wr16(REG_CMD_WRITE, s_wp);                   /* hand the new commands to the coprocessor */
  return true;
}

void eve_cmd(uint32_t w)
{
  if (s_len + 4u > sizeof(s_buf)) flush();
  s_buf[s_len++] = (uint8_t)w;
  s_buf[s_len++] = (uint8_t)(w >> 8);
  s_buf[s_len++] = (uint8_t)(w >> 16);
  s_buf[s_len++] = (uint8_t)(w >> 24);
}

void eve_dl_start(void) { eve_cmd(CMD_DLSTART); }

void eve_cmd_text(int16_t x, int16_t y, uint16_t font, uint16_t options, const char *s)
{
  eve_cmd(CMD_TEXT);
  eve_cmd(((uint32_t)(uint16_t)y << 16) | (uint16_t)x);
  eve_cmd(((uint32_t)options << 16) | font);
  uint32_t n = (uint32_t)strlen(s) + 1u;          /* include the terminating 0 */
  uint32_t w = 0; uint32_t i;
  for (i = 0; i < n; i++) {
    w |= (uint32_t)(uint8_t)s[i] << (8u * (i & 3u));
    if ((i & 3u) == 3u) { eve_cmd(w); w = 0; }
  }
  if (n & 3u) eve_cmd(w);                          /* pad to a 4-byte boundary */
}

void eve_cmd_gradient(int16_t x0, int16_t y0, uint32_t rgb0, int16_t x1, int16_t y1, uint32_t rgb1)
{
  eve_cmd(CMD_GRADIENT);
  eve_cmd(((uint32_t)(uint16_t)y0 << 16) | (uint16_t)x0);
  eve_cmd(rgb0 & 0xFFFFFFu);
  eve_cmd(((uint32_t)(uint16_t)y1 << 16) | (uint16_t)x1);
  eve_cmd(rgb1 & 0xFFFFFFu);
}

void eve_cmd_romfont(uint32_t handle, uint32_t rom_slot)
{
  eve_cmd(CMD_ROMFONT);
  eve_cmd(handle);
  eve_cmd(rom_slot);
}

bool eve_dl_swap(void)
{
  eve_cmd(EVE_DISPLAY());
  eve_cmd(CMD_SWAP);
  bool ok = flush();
  if (ok) {
    ok = false;
    for (int i = 0; i < 200; i++) {                /* wait until the coprocessor has caught up */
      uint16_t rp = eve_rd16(REG_CMD_READ) & 0xFFFu;
      if (rp == 0xFFFu) break;                     /* fault */
      if (rp == s_wp) { ok = true; break; }
      delay_ms(1);
    }
  }
  if (!ok) {                                       /* recover from a coprocessor fault */
    eve_wr8(REG_CPURESET, 1);
    eve_wr16(REG_CMD_READ, 0);
    eve_wr16(REG_CMD_WRITE, 0);
    s_wp = 0; s_len = 0;
    eve_wr8(REG_CPURESET, 0);
  }
  return ok;
}
