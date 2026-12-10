#ifndef EVE_DRIVER_H
#define EVE_DRIVER_H
#include <stdbool.h>
#include <stdint.h>

/* BT815 (U12) driver: bring-up, 800x480 RGB timing for the DLC-T5.0AHR#2 panel,
 * PWM backlight, and a small coprocessor command-list builder. */

#define EVE_W  800
#define EVE_H  480

/* ---- panel timing (DLC-T5.0AHR#2 / ST7265, typical values from its datasheet) ---- */
#define LCD_HCYCLE   816     /* 800 + hsync 4 + back porch 8 + front porch 4       */
#define LCD_HOFFSET   12     /* hsync + back porch                                 */
#define LCD_HSYNC0     0
#define LCD_HSYNC1     4
#define LCD_VCYCLE   512     /* 480 + vsync 4 + back porch 16 + front porch 12     */
#define LCD_VOFFSET   20     /* vsync + back porch                                 */
#define LCD_VSYNC0     0
#define LCD_VSYNC1     4
#define LCD_PCLK_DIV   3     /* 72 MHz / 3 = 24 MHz pixel clock (panel: 23..27)    */
#define LCD_PCLK_POL   1     /* try 0 if the right/left edge looks noisy            */
#define LCD_SWIZZLE    0     /* RGB order: try 1..7 if red/blue are swapped        */

typedef enum {
  EVE_OK = 0,
  EVE_ERR_NO_ID,        /* REG_ID never read 0x7C: SPI wiring, PD_N, power or clock */
  EVE_ERR_NO_CPU,       /* chip answered but its engines did not come out of reset  */
  EVE_ERR_NO_VIDEO      /* chip OK, but REG_FRAMES not counting                      */
} eve_status_t;

eve_status_t eve_init(void);        /* blocking, roughly 100..900 ms */
bool     eve_used_crystal(void);    /* true = running from Y2, false = internal oscillator */
uint32_t eve_chip_id(void);         /* ROM_CHIPID read during init */
uint32_t eve_frames(void);          /* REG_FRAMES: counts up while video is being output */

void eve_set_backlight(uint8_t duty);       /* 0..128, PWM on the BACKLIGHT pin (10 kHz) */

/* ---- memory access ---- */
uint32_t eve_rd32(uint32_t addr);
uint16_t eve_rd16(uint32_t addr);
uint8_t  eve_rd8 (uint32_t addr);
void     eve_wr32(uint32_t addr, uint32_t v);
void     eve_wr16(uint32_t addr, uint16_t v);
void     eve_wr8 (uint32_t addr, uint8_t v);
void     eve_ram_write(uint32_t addr, const uint8_t *data, uint32_t n);
void     eve_ram_read(uint32_t addr, uint8_t *data, uint32_t n);   /* bulk write, e.g. a bitmap into RAM_G (addr 0..0xFFFFF) */

/* ---- coprocessor command list ---- */
void eve_dl_start(void);                          /* CMD_DLSTART */
void eve_cmd(uint32_t word);                      /* append one 32-bit word */
void eve_cmd_text(int16_t x, int16_t y, uint16_t font, uint16_t options, const char *s);
void eve_cmd_gradient(int16_t x0, int16_t y0, uint32_t rgb0, int16_t x1, int16_t y1, uint32_t rgb1);
bool eve_dl_swap(void);                           /* DISPLAY + CMD_SWAP, wait until done; false = fault */

/* ---- display-list words (BT81x programmer guide) ---- */
#define EVE_DISPLAY()                 0x00000000UL
#define EVE_CLEAR_COLOR_RGB(r,g,b)    ((2UL<<24)|(((uint32_t)(r)&255UL)<<16)|(((uint32_t)(g)&255UL)<<8)|((uint32_t)(b)&255UL))
#define EVE_COLOR_RGB(r,g,b)          ((4UL<<24)|(((uint32_t)(r)&255UL)<<16)|(((uint32_t)(g)&255UL)<<8)|((uint32_t)(b)&255UL))
#define EVE_POINT_SIZE(s)             ((13UL<<24)|((uint32_t)(s)&8191UL))
#define EVE_LINE_WIDTH(w)             ((14UL<<24)|((uint32_t)(w)&4095UL))
#define EVE_BEGIN(p)                  ((31UL<<24)|((uint32_t)(p)&15UL))
#define EVE_END()                     (33UL<<24)
#define EVE_BITMAP_SOURCE(a)          ((1UL<<24)|((uint32_t)(a)&0x3FFFFFUL))
#define EVE_BITMAP_LAYOUT(fmt,stride,h) ((7UL<<24)|(((uint32_t)(fmt)&31UL)<<19)|(((uint32_t)(stride)&1023UL)<<9)|((uint32_t)(h)&511UL))
#define EVE_BITMAP_SIZE(filter,wx,wy,w,h) ((8UL<<24)|(((uint32_t)(filter)&1UL)<<20)|(((uint32_t)(wx)&1UL)<<19)|(((uint32_t)(wy)&1UL)<<18)|(((uint32_t)(w)&511UL)<<9)|((uint32_t)(h)&511UL))
#define EVE_BITMAP_LAYOUT_H(strideH,hH) ((40UL<<24)|(((uint32_t)(strideH)&3UL)<<2)|((uint32_t)(hH)&3UL))   /* BT815: stride/height bits 10-11 / 9-10 */
#define EVE_BITMAP_SIZE_H(w,h)        ((41UL<<24)|((((uint32_t)(w)>>9)&3UL)<<2)|(((uint32_t)(h)>>9)&3UL))     /* BT815: width/height bits 9-10 */
#define EVE_FMT_RGB565 7
#define EVE_CLEAR(c,s,t)              ((38UL<<24)|(((uint32_t)(c)&1UL)<<2)|(((uint32_t)(s)&1UL)<<1)|((uint32_t)(t)&1UL))
#define EVE_VERTEX2F(x,y)             ((1UL<<30)|((((uint32_t)(int32_t)(x))&32767UL)<<15)|(((uint32_t)(int32_t)(y))&32767UL))
#define EVE_PX(v)                     ((int32_t)(v) * 16)       /* pixels -> 1/16 pixel units */
#define EVE_VERTEX(xpx,ypx)           EVE_VERTEX2F(EVE_PX(xpx), EVE_PX(ypx))
#define EVE_BITMAPS     1
#define EVE_POINTS      2
#define EVE_LINES       3
#define EVE_LINE_STRIP  4
#define EVE_RECTS       9
#define EVE_OPT_CENTERX 512
#define EVE_OPT_CENTERY 1024
#define EVE_OPT_CENTER  1536
#define EVE_OPT_RIGHTX  2048

/* ---- added for the phone UI (opcodes from the BT81x programmer guide) ---- */
#define EVE_BITMAP_HANDLE(h)          ((5UL<<24)|((uint32_t)(h)&31UL))
#define EVE_COLOR_A(a)                ((16UL<<24)|((uint32_t)(a)&255UL))
#define EVE_BITMAP_TRANSFORM_A(v)     ((21UL<<24)|((uint32_t)(v)&0x1FFFFUL))   /* 8.8 fixed: 256 = 1.0, 64 = draw 4x larger */
#define EVE_BITMAP_TRANSFORM_B(v)     ((22UL<<24)|((uint32_t)(v)&0x1FFFFUL))
#define EVE_BITMAP_TRANSFORM_D(v)     ((24UL<<24)|((uint32_t)(v)&0x1FFFFUL))
#define EVE_BITMAP_TRANSFORM_E(v)     ((25UL<<24)|((uint32_t)(v)&0x1FFFFUL))
#define EVE_SAVE_CONTEXT()            (34UL<<24)
#define EVE_RESTORE_CONTEXT()         (35UL<<24)
#define EVE_SCISSOR_XY(x,y)           ((27UL<<24)|(((uint32_t)(x)&2047UL)<<11)|((uint32_t)(y)&2047UL))
#define EVE_SCISSOR_SIZE(w,h)         ((28UL<<24)|(((uint32_t)(w)&4095UL)<<12)|((uint32_t)(h)&4095UL))
#define EVE_FMT_ARGB1555 0
#define EVE_FMT_L8       3
#define EVE_FMT_ARGB4    6
#define EVE_FILTER_NEAREST  0
#define EVE_FILTER_BILINEAR 1

/* CMD_ROMFONT: attach one of the big ROM fonts 32..34 to a bitmap handle (0..31) so CMD_TEXT can use it */
void eve_cmd_romfont(uint32_t handle, uint32_t rom_slot);

#endif
