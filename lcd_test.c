#include "lcd_test.h"
#include "eve.h"

static void u32str(char *dst, uint32_t v)       /* write decimal, no terminator */
{
  char t[11]; int n = 0;
  do { t[n++] = (char)('0' + v % 10u); v /= 10u; } while (v);
  while (n) *dst++ = t[--n];
  *dst = 0;
}

static void cat(char *dst, const char *s) { while (*dst) dst++; while ((*dst++ = *s++)) { } }

static void rect(int x0, int y0, int x1, int y1)       /* filled, pixels, x1/y1 exclusive-ish */
{
  eve_cmd(EVE_VERTEX(x0, y0));
  eve_cmd(EVE_VERTEX(x1, y1));
}

static void line(int x0, int y0, int x1, int y1)
{
  eve_cmd(EVE_VERTEX(x0, y0));
  eve_cmd(EVE_VERTEX(x1, y1));
}

static void corner_marks(void)                          /* 8x8 magenta squares: shows nothing is cropped */
{
  eve_cmd(EVE_COLOR_RGB(255, 0, 255));
  eve_cmd(EVE_BEGIN(EVE_RECTS));
  rect(0, 0, 8, 8);
  rect(EVE_W - 8, 0, EVE_W, 8);
  rect(0, EVE_H - 8, 8, EVE_H);
  rect(EVE_W - 8, EVE_H - 8, EVE_W, EVE_H);
  eve_cmd(EVE_END());
}

static void page_status(const lcd_status_t *s)
{
  static const uint8_t bars[8][3] = {
    {255,255,255},{255,255,0},{0,255,255},{0,255,0},{255,0,255},{255,0,0},{0,0,255},{0,0,0}
  };
  char b[48];

  eve_cmd(EVE_CLEAR_COLOR_RGB(0, 0, 0));
  eve_cmd(EVE_CLEAR(1, 1, 1));
  eve_cmd_gradient(0, 0, 0x001A3A, 0, EVE_H, 0x000000);

  eve_cmd(EVE_COLOR_RGB(255, 255, 255));
  eve_cmd_text(EVE_W / 2, 28, 31, EVE_OPT_CENTER, "Feature Phone - LCD test");
  eve_cmd(EVE_COLOR_RGB(160, 200, 255));
  eve_cmd_text(EVE_W / 2, 66, 27, EVE_OPT_CENTER, "BT815 + 5.0 in 800x480 RGB panel");

  /* colour bars */
  eve_cmd(EVE_BEGIN(EVE_RECTS));
  for (int i = 0; i < 8; i++) {
    eve_cmd(EVE_COLOR_RGB(bars[i][0], bars[i][1], bars[i][2]));
    rect(i * 100, 96, i * 100 + 100, 236);
  }
  /* grey ramp, 16 steps */
  for (int i = 0; i < 16; i++) {
    eve_cmd(EVE_COLOR_RGB(i * 17, i * 17, i * 17));
    rect(i * 50, 244, i * 50 + 50, 292);
  }
  eve_cmd(EVE_END());

  /* status text, two columns */
  eve_cmd(EVE_COLOR_RGB(255, 255, 255));
  const int y0 = 312, dy = 30;

  eve_cmd(EVE_COLOR_RGB(s->modem_up ? 120 : 255, s->modem_up ? 255 : 120, 120));
  eve_cmd_text(24, y0, 27, 0, s->modem_up ? "Modem STATUS: UP" : "Modem STATUS: down");
  eve_cmd(EVE_COLOR_RGB(s->modem_at_ok ? 120 : 255, s->modem_at_ok ? 255 : 120, 120));
  eve_cmd_text(24, y0 + dy, 27, 0, s->modem_at_ok ? "Modem AT: OK" : "Modem AT: no reply");
  eve_cmd(EVE_COLOR_RGB(s->led_ok ? 120 : 255, s->led_ok ? 255 : 120, 120));
  eve_cmd_text(24, y0 + 2 * dy, 27, 0, s->led_ok ? "LED driver: OK" : "LED driver: NO ANSWER");
  eve_cmd(EVE_COLOR_RGB(s->keypad_ok ? 120 : 255, s->keypad_ok ? 255 : 120, 120));
  eve_cmd_text(24, y0 + 3 * dy, 27, 0, s->keypad_ok ? "Keypad: OK" : "Keypad: NO ANSWER");

  eve_cmd(EVE_COLOR_RGB(255, 255, 255));
  b[0] = 0; cat(b, "Last key: "); cat(b, s->last_key ? s->last_key : "-");
  eve_cmd_text(424, y0, 27, 0, b);
  b[0] = 0; cat(b, "Backlight: "); { char n[12]; u32str(n, ((uint32_t)s->backlight * 100u) / 128u); cat(b, n); cat(b, " %"); }
  eve_cmd_text(424, y0 + dy, 27, 0, b);
  b[0] = 0; cat(b, "Uptime: "); { char n[12]; u32str(n, s->uptime_s); cat(b, n); cat(b, " s"); }
  eve_cmd_text(424, y0 + 2 * dy, 27, 0, b);
  b[0] = 0; cat(b, "Frames: "); { char n[12]; u32str(n, s->frames); cat(b, n); }
  cat(b, s->crystal ? "  (Y2)" : "  (INT OSC)");
  eve_cmd_text(424, y0 + 3 * dy, 27, 0, b);

  /* 5th row: MMC asset pack */
  if (s->mmc_files >= 0) {
    eve_cmd(EVE_COLOR_RGB(120, 255, 120));
    b[0] = 0; cat(b, "MMC: pack OK, files: "); { char n[12]; u32str(n, (uint32_t)s->mmc_files); cat(b, n); }
    eve_cmd_text(24, y0 + 4 * dy, 27, 0, b);
  } else {
    eve_cmd(EVE_COLOR_RGB(255, 120, 120));
    eve_cmd_text(24, y0 + 4 * dy, 27, 0, s->mmc_files == -1 ? "MMC: no card" : "MMC: no asset pack");
  }

  eve_cmd(EVE_COLOR_RGB(140, 140, 140));
  eve_cmd_text(EVE_W / 2, 468, 20, EVE_OPT_CENTER, "MENU left/right: next test page     MENU up/down: brightness");
  corner_marks();
}

static void page_solid(uint8_t r, uint8_t g, uint8_t b, const char *name, bool dark_text)
{
  eve_cmd(EVE_CLEAR_COLOR_RGB(r, g, b));
  eve_cmd(EVE_CLEAR(1, 1, 1));
  corner_marks();
  if (dark_text) eve_cmd(EVE_COLOR_RGB(0, 0, 0)); else eve_cmd(EVE_COLOR_RGB(255, 255, 255));
  eve_cmd_text(EVE_W / 2, EVE_H / 2, 31, EVE_OPT_CENTER, name);
}

static void page_grid(void)
{
  eve_cmd(EVE_CLEAR_COLOR_RGB(24, 24, 24));
  eve_cmd(EVE_CLEAR(1, 1, 1));

  eve_cmd(EVE_COLOR_RGB(90, 90, 90));                    /* 50 px grid */
  eve_cmd(EVE_LINE_WIDTH(8));
  eve_cmd(EVE_BEGIN(EVE_LINES));
  for (int x = 50; x < EVE_W; x += 50) line(x, 0, x, EVE_H);
  for (int y = 50; y < EVE_H; y += 50) line(0, y, EVE_W, y);
  eve_cmd(EVE_END());

  eve_cmd(EVE_COLOR_RGB(255, 255, 0));                   /* diagonals */
  eve_cmd(EVE_BEGIN(EVE_LINES));
  line(0, 0, EVE_W - 1, EVE_H - 1);
  line(EVE_W - 1, 0, 0, EVE_H - 1);
  eve_cmd(EVE_END());

  eve_cmd(EVE_COLOR_RGB(0, 200, 255));                   /* circle in the middle: aspect check */
  eve_cmd(EVE_POINT_SIZE(16 * 150));
  eve_cmd(EVE_BEGIN(EVE_POINTS));
  eve_cmd(EVE_VERTEX(EVE_W / 2, EVE_H / 2));
  eve_cmd(EVE_END());
  eve_cmd(EVE_COLOR_RGB(24, 24, 24));
  eve_cmd(EVE_POINT_SIZE(16 * 146));
  eve_cmd(EVE_BEGIN(EVE_POINTS));
  eve_cmd(EVE_VERTEX(EVE_W / 2, EVE_H / 2));
  eve_cmd(EVE_END());

  eve_cmd(EVE_COLOR_RGB(255, 255, 255));                 /* 1-px white frame on the very edge */
  eve_cmd(EVE_LINE_WIDTH(16));
  eve_cmd(EVE_BEGIN(EVE_LINE_STRIP));
  eve_cmd(EVE_VERTEX(0, 0));
  eve_cmd(EVE_VERTEX(EVE_W - 1, 0));
  eve_cmd(EVE_VERTEX(EVE_W - 1, EVE_H - 1));
  eve_cmd(EVE_VERTEX(0, EVE_H - 1));
  eve_cmd(EVE_VERTEX(0, 0));
  eve_cmd(EVE_END());

  corner_marks();
  eve_cmd(EVE_COLOR_RGB(255, 255, 255));
  eve_cmd_text(EVE_W / 2, EVE_H / 2, 29, EVE_OPT_CENTER, "800 x 480 grid");
}

static void page_mmc(const lcd_status_t *s)
{
  char b[48]; char n[12];
  eve_cmd(EVE_CLEAR_COLOR_RGB(0, 0, 0));
  eve_cmd(EVE_CLEAR(1, 1, 1));
  eve_cmd_gradient(0, 0, 0x102040, 0, EVE_H, 0x000000);
  eve_cmd(EVE_COLOR_RGB(255, 255, 255));
  eve_cmd_text(EVE_W / 2, 36, 31, EVE_OPT_CENTER, "Picture read from the MMC");
  if (s->logo_w) {
    int x = (EVE_W - s->logo_w) / 2, y = (EVE_H - s->logo_h) / 2;
    eve_cmd(EVE_BITMAP_SOURCE(0));
    eve_cmd(EVE_BITMAP_LAYOUT(EVE_FMT_RGB565, s->logo_w * 2u, s->logo_h));
    eve_cmd(EVE_BITMAP_SIZE(0, 0, 0, s->logo_w, s->logo_h));
    eve_cmd(EVE_BEGIN(EVE_BITMAPS));
    eve_cmd(EVE_VERTEX(x, y));
    eve_cmd(EVE_END());
    b[0] = 0; cat(b, "logo.img  "); u32str(n, s->logo_w); cat(b, n); cat(b, " x "); u32str(n, s->logo_h); cat(b, n);
    eve_cmd_text(EVE_W / 2, EVE_H - 60, 27, EVE_OPT_CENTER, b);
  } else {
    eve_cmd(EVE_COLOR_RGB(255, 140, 140));
    eve_cmd_text(EVE_W / 2, EVE_H / 2, 29, EVE_OPT_CENTER, s->mmc_files == -1 ? "No MMC card found" : "No logo.img in the MMC pack");
  }
  corner_marks();
}

static void page_photo(const lcd_status_t *s)
{
  eve_cmd(EVE_CLEAR_COLOR_RGB(0, 0, 0));
  eve_cmd(EVE_CLEAR(1, 1, 1));
  if (s->photo_w) {
    uint32_t stride = (uint32_t)s->photo_w * 2u;
    int x = ((int)EVE_W - (int)s->photo_w) / 2, y = ((int)EVE_H - (int)s->photo_h) / 2;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    eve_cmd(EVE_COLOR_RGB(255, 255, 255));
    eve_cmd(EVE_BITMAP_SOURCE(LCD_PHOTO_ADDR));
    eve_cmd(EVE_BITMAP_LAYOUT(EVE_FMT_RGB565, stride & 1023u, s->photo_h));
    eve_cmd(EVE_BITMAP_LAYOUT_H(stride >> 10, s->photo_h >> 9));      /* pictures wider than 511 pixels */
    eve_cmd(EVE_BITMAP_SIZE(0, 0, 0, s->photo_w, s->photo_h));
    eve_cmd(EVE_BITMAP_SIZE_H(s->photo_w, s->photo_h));
    eve_cmd(EVE_BEGIN(EVE_BITMAPS));
    eve_cmd(EVE_VERTEX(x, y));
    eve_cmd(EVE_END());
  } else {
    eve_cmd(EVE_COLOR_RGB(255, 140, 140));
    eve_cmd_text(EVE_W / 2, EVE_H / 2, 29, EVE_OPT_CENTER, s->mmc_files == -1 ? "No MMC card found" : "No photo.img in the MMC pack");
  }
}

bool lcd_draw_page(uint8_t page, const lcd_status_t *st)
{
  eve_dl_start();
  switch (page) {
    default:
    case 0: page_status(st); break;
    case 1: page_solid(255, 0, 0,     "RED",   false); break;
    case 2: page_solid(0, 255, 0,     "GREEN", true);  break;
    case 3: page_solid(0, 0, 255,     "BLUE",  false); break;
    case 4: page_solid(255, 255, 255, "WHITE", true);  break;
    case 5: page_solid(0, 0, 0,       "BLACK", false); break;
    case 6: page_grid(); break;
    case 7: page_mmc(st); break;
    case 8: page_photo(st); break;
  }
  return eve_dl_swap();
}
