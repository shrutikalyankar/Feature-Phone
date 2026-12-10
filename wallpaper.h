#ifndef WALLPAPER_MODULE_H
#define WALLPAPER_MODULE_H
#include <stdbool.h>
#include <stdint.h>

/* Home-screen wallpaper sent over Bluetooth. File "wallpaper.img" in the file store (userfs), same IMG0 layout as the asset
 * pack pictures: 'IMG0', width u16, height u16, format u16 (7 = RGB565), 0 u16, then 400x240 RGB565 little-endian pixels
 * (192000 bytes). It is copied into the top of the BT815's display memory and drawn 2x enlarged behind the Home screen.
 * The UI asset pictures must end below WALLPAPER_ADDR (assets.c checks). */
#define WALLPAPER_WIDTH      400u
#define WALLPAPER_HEIGHT      240u
#define WALLPAPER_BYTES  (WALLPAPER_WIDTH * WALLPAPER_HEIGHT * 2u)
#define WALLPAPER_ADDR   ((1024u * 1024u) - WALLPAPER_BYTES)     /* 0xD1400 */
#define WALLPAPER_FILE   "wallpaper.img"

void wallpaper_reload(void);        /* (re)read the file and copy it to display memory in the background; call at boot and after uploads */
void wallpaper_task(void);          /* scheduler: a few sectors per pass */
bool wallpaper_loaded(void);
void wallpaper_draw(void);          /* into the display list being built (Home background) */

#endif
