#ifndef LCD_TEST_H
#define LCD_TEST_H
#include <stdbool.h>
#include <stdint.h>

/* What the status page shows. Filled in by app.c before each redraw. */
typedef struct {
  bool        modem_up;       /* STATUS line via keypad scanner */
  bool        modem_at_ok;    /* modem answered AT */
  bool        led_ok;         /* LP5030 answered on I2C */
  bool        keypad_ok;      /* TCA8418 answered on I2C */
  const char *last_key;       /* name of last key, or "-" */
  uint32_t    uptime_s;
  uint8_t     backlight;      /* 0..128 */
  uint32_t    frames;         /* BT815 REG_FRAMES */
  bool        crystal;        /* BT815 clock source */
  int16_t     mmc_files;      /* >=0 files in the asset pack, -1 no card, -2 card but no valid pack */
  uint16_t    logo_w, logo_h; /* logo.img loaded into RAM_G address 0 (0 = none) */
  uint16_t    photo_w, photo_h; /* photo.img loaded into RAM_G at LCD_PHOTO_ADDR (0 = none) */
} lcd_status_t;

#define LCD_PAGE_COUNT 9
#define LCD_LOGO_MAX_BYTES 131072u     /* logo.img lives at RAM_G 0 .. 128 KiB */
#define LCD_PHOTO_ADDR     131072u     /* photo.img starts here, can be up to 896 KiB (800 x 480 x 2 = 750 KiB) */
#define LCD_PHOTO_MAX_BYTES (1048576u - LCD_PHOTO_ADDR)
/* 0 status + colour bars, 1 red, 2 green, 3 blue, 4 white, 5 black, 6 grid/geometry, 7 logo from the MMC, 8 full-screen photo from the MMC */
bool lcd_draw_page(uint8_t page, const lcd_status_t *st);

#endif
