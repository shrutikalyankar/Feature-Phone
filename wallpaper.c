#include <string.h>
#include "wallpaper.h"
#include "userfs.h"
#include "eve.h"
#include "ui.h"
#include "rtt_min.h"

#define SECTORS_PER_STEP 4u

typedef enum { W_IDLE, W_LOADING } wstate_t;

static wstate_t    state;
static bool        loaded;
static ufs_entry_t ent;
static uint32_t    off;

bool wallpaper_loaded(void) { return loaded; }

void wallpaper_reload(void)
{
  bool was = loaded;
  loaded = false;
  state = W_IDLE;
  uint8_t h[12];
  if (!userfs_mounted() || !userfs_find(WALLPAPER_FILE, &ent)) { if (was) ui_dirty(); return; }
  if (ent.size != 12u + WALLPAPER_BYTES || !userfs_read(&ent, 0, h, 12) || memcmp(h, "IMG0", 4) != 0
      || (h[4] | (h[5] << 8)) != (int)WALLPAPER_WIDTH || (h[6] | (h[7] << 8)) != (int)WALLPAPER_HEIGHT || h[8] != 7u) {
    rtt_puts("[wallpaper] file is not a 400x240 RGB565 IMG0 picture, ignored\r\n");
    if (was) ui_dirty();
    return;
  }
  off = 0;
  state = W_LOADING;
}

void wallpaper_task(void)
{
  if (state != W_LOADING) return;
  uint8_t buf[512];
  for (unsigned n = 0; n < SECTORS_PER_STEP && off < WALLPAPER_BYTES; n++) {
    uint32_t len = WALLPAPER_BYTES - off;
    if (len > 512u) len = 512u;
    if (!userfs_read(&ent, 12u + off, buf, len)) { rtt_puts("[wallpaper] read error\r\n"); state = W_IDLE; return; }
    eve_ram_write(WALLPAPER_ADDR + off, buf, len);
    off += len;
  }
  if (off >= WALLPAPER_BYTES) {
    state = W_IDLE;
    loaded = true;
    rtt_puts("[wallpaper] loaded\r\n");
    ui_dirty();
  }
}

void wallpaper_draw(void)
{
  eve_cmd(EVE_COLOR_RGB(255, 255, 255));
  eve_cmd(EVE_COLOR_A(255));
  eve_cmd(EVE_BITMAP_HANDLE(0));
  eve_cmd(EVE_BITMAP_SOURCE(WALLPAPER_ADDR));
  eve_cmd(EVE_BITMAP_LAYOUT(EVE_FMT_RGB565, (WALLPAPER_WIDTH * 2u) & 1023u, WALLPAPER_HEIGHT & 511u));
  eve_cmd(EVE_BITMAP_LAYOUT_H((WALLPAPER_WIDTH * 2u) >> 10, WALLPAPER_HEIGHT >> 9));
  eve_cmd(EVE_BITMAP_TRANSFORM_A(128));                   /* draw 2x larger */
  eve_cmd(EVE_BITMAP_TRANSFORM_E(128));
  eve_cmd(EVE_BITMAP_SIZE(EVE_FILTER_BILINEAR, 0, 0, 800u & 511u, 480u & 511u));
  eve_cmd(EVE_BITMAP_SIZE_H(800u, 480u));
  eve_cmd(EVE_BEGIN(EVE_BITMAPS));
  eve_cmd(EVE_VERTEX(0, 0));
  eve_cmd(EVE_END());
  eve_cmd(EVE_BITMAP_TRANSFORM_A(256));
  eve_cmd(EVE_BITMAP_TRANSFORM_E(256));
  eve_cmd(EVE_COLOR_RGB(0, 0, 0));                        /* darken a little so icons and text stay readable */
  eve_cmd(EVE_COLOR_A(70));
  eve_cmd(EVE_LINE_WIDTH(16));
  eve_cmd(EVE_BEGIN(EVE_RECTS));
  eve_cmd(EVE_VERTEX(0, 0));
  eve_cmd(EVE_VERTEX(800, 480));
  eve_cmd(EVE_END());
  eve_cmd(EVE_COLOR_A(255));
  eve_cmd(EVE_COLOR_RGB(255, 255, 255));
}
