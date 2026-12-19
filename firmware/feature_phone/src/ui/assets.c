#include <string.h>
#include "assets.h"
#include "events.h"
#include "fpak.h"
#include "eve.h"
#include "rtt_min.h"
#include "sys_time.h"

#include "wallpaper.h"
#define RAM_G_SIZE        WALLPAPER_ADDR          /* the top 192 KB of display memory belong to the wallpaper */
#define SECTORS_PER_STEP  4u                 /* ~2 KiB per scheduler pass keeps the keys and modem responsive */

static const char *const files[A_COUNT] = {
  "bg_home.img", "bg_boot.img", "bg_dial.img", "bg_call.img",
  "ic_dial.img", "ic_contacts.img", "ic_msg.img", "ic_settings.img",
  "ic_call.img", "ic_end.img", "ic_back.img", "ic_del.img", "ic_clear.img", "ic_spk.img", "ic_mute.img",
};

static asset_t      tab[A_COUNT];
static bool         s_active, s_done;
static uint8_t      s_idx;                   /* asset being copied */
static fpak_entry_t s_e;
static uint32_t     s_off, s_total;          /* bytes copied / to copy for the current asset */
static uint32_t     s_next_addr;             /* RAM_G bump allocator */
static uint8_t      s_loaded;
static uint32_t     s_t_start;

static uint8_t bytes_per_pixel(uint8_t fmt)
{
  switch (fmt) {
    case EVE_FMT_RGB565: case EVE_FMT_ARGB4: case EVE_FMT_ARGB1555: return 2;
    case EVE_FMT_L8: return 1;
    default: return 0;
  }
}

/* open asset s_idx: read the IMG0 header and reserve display memory. false = skip it */
static bool open_current(void)
{
  uint8_t h[12];
  if (!fpak_find(files[s_idx], &s_e)) return false;
  if (s_e.size < 12u || !fpak_read(&s_e, 0, h, 12) || memcmp(h, "IMG0", 4) != 0) {
    rtt_puts("[assets] "); rtt_puts(files[s_idx]); rtt_puts(": no IMG0 header\r\n"); return false;
  }
  uint16_t w = (uint16_t)(h[4] | (h[5] << 8)), hh = (uint16_t)(h[6] | (h[7] << 8));
  uint8_t fmt = h[8];
  uint8_t bpp = bytes_per_pixel(fmt);
  uint32_t total = (uint32_t)w * hh * bpp;
  if (!bpp || !w || !hh || w > 1024u || hh > 1024u || s_e.size < 12u + total || s_next_addr + total > RAM_G_SIZE) {
    rtt_puts("[assets] "); rtt_puts(files[s_idx]); rtt_puts(": unsupported or does not fit\r\n"); return false;
  }
  tab[s_idx].addr = s_next_addr;
  tab[s_idx].w = w; tab[s_idx].h = hh; tab[s_idx].fmt = fmt; tab[s_idx].bpp2 = bpp;
  s_off = 0; s_total = total;
  return true;
}

void assets_start(bool pack_ok)
{
  memset(tab, 0, sizeof(tab));
  s_next_addr = 0; s_idx = 0; s_loaded = 0; s_total = 0;
  s_active = pack_ok; s_done = !pack_ok;
  s_t_start = sys_ms();
  if (!pack_ok) { rtt_puts("[assets] no asset pack: using built-in drawing\r\n"); ev_post(EV_ASSETS, 0, 0); return; }
  while (s_idx < A_COUNT && !open_current()) s_idx++;
}

void assets_task(void)
{
  if (!s_active) return;
  if (s_idx >= A_COUNT) {
    s_active = false; s_done = true;
    rtt_puts("[assets] "); char b[12]; u32_to_str(b, s_loaded); rtt_puts(b); rtt_puts(" of ");
    u32_to_str(b, A_COUNT); rtt_puts(b); rtt_puts(" UI pictures in display memory (");
    u32_to_str(b, s_next_addr / 1024u); rtt_puts(b); rtt_puts(" KiB) in ");
    u32_to_str(b, sys_ms() - s_t_start); rtt_puts(b); rtt_puts(" ms\r\n");
    ev_post(EV_ASSETS, 0, s_loaded);
    return;
  }
  uint8_t buf[512];
  for (unsigned n = 0; n < SECTORS_PER_STEP && s_off < s_total; n++) {
    uint32_t len = s_total - s_off; if (len > 512u) len = 512u;
    if (!fpak_read(&s_e, 12u + s_off, buf, len)) {
      rtt_puts("[assets] read error in "); rtt_puts(files[s_idx]); rtt_puts("\r\n");
      s_total = 0; break;
    }
    eve_ram_write(tab[s_idx].addr + s_off, buf, len);
    s_off += len;
  }
  if (s_off >= s_total) {
    if (s_total) {
      tab[s_idx].loaded = true; s_loaded++;
      s_next_addr += (s_total + 15u) & ~15u;
    }
    s_idx++;
    while (s_idx < A_COUNT && !open_current()) s_idx++;
  }
}

bool    assets_done(void)     { return s_done; }
uint8_t assets_progress(void) { return s_done ? 100u : (uint8_t)((uint32_t)s_idx * 100u / A_COUNT); }

const asset_t *asset(asset_id_t id) { return (id < A_COUNT && tab[id].loaded) ? &tab[id] : 0; }
