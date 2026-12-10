#ifndef ASSETS_H
#define ASSETS_H
#include <stdbool.h>
#include <stdint.h>

/* Pre-rendered UI pictures stored in the MMC asset pack (made by tools/make_ui_assets.py + make_pack.py).
 * At boot they are copied once into the BT815's display memory (RAM_G), a few sectors per scheduler pass, so pages
 * can switch instantly. A missing file is simply skipped and the UI draws a fallback instead.
 *
 * To add a picture: add an id here, add its file name in assets.c, and draw it with ui_image(). */
typedef enum {
  A_BG_HOME = 0, A_BG_BOOT, A_BG_DIAL, A_BG_CALL,
  A_IC_DIAL, A_IC_CONTACTS, A_IC_MSG, A_IC_SETTINGS,
  A_IC_CALL, A_IC_END, A_IC_BACK, A_IC_DEL, A_IC_CLEAR, A_IC_SPK, A_IC_MUTE,
  A_COUNT
} asset_id_t;

typedef struct {
  bool     loaded;
  uint32_t addr;          /* RAM_G address */
  uint16_t w, h;
  uint8_t  fmt;           /* EVE bitmap format (7 RGB565, 6 ARGB4, ...) */
  uint8_t  bpp2;          /* bytes per pixel */
} asset_t;

void           assets_start(bool pack_ok);   /* call after fpak_open(); false = nothing to load */
void           assets_task(void);            /* copies up to a few sectors per call */
bool           assets_done(void);
uint8_t        assets_progress(void);        /* 0..100 */
const asset_t *asset(asset_id_t id);         /* NULL if not loaded */

#endif
