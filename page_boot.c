/* Power-on: "Desk Phone / System Booting..." while the UI pictures load from the MMC, then the credits. */
#include "ui.h"
#include "eve.h"
#include "sys_time.h"

/* ---------------- boot ---------------- */
static uint32_t boot_t0;
static uint8_t  boot_prog = 255;

static void boot_enter(void) { boot_t0 = sys_ms(); }

static void boot_tick(uint32_t now)
{
  uint8_t p = assets_progress();
  if (p != boot_prog) { boot_prog = p; ui_dirty(); }
  uint32_t t = now - boot_t0;
  if ((t >= UI_BOOT_MIN_MS && assets_done()) || t >= UI_BOOT_MAX_MS) ui_goto(&page_credits);
}

static void boot_draw(void)
{
  eve_cmd_gradient(0, 0, 0x14284Fu, 0, UI_H, 0x02040Au);        /* never a picture: it is still loading */
  ui_text(UI_W / 2, 196, 31, EVE_OPT_CENTER, C_WHITE, "Desk Phone");
  ui_text(UI_W / 2, 254, 28, EVE_OPT_CENTER, 0xA8C8FFu, "System Booting... Please wait");
  int x0 = 260, x1 = 540, y0 = 300, y1 = 308;
  ui_rrect(x0, y0, x1, y1, 4, C_WHITE, 40);
  int w = ((x1 - x0) * (boot_prog > 100 ? 0 : boot_prog)) / 100;
  if (w >= 8) ui_rrect(x0, y0, x0 + w, y1, 4, C_ACCENT, 255);
}

const page_t page_boot = { "boot", boot_enter, 0, boot_tick, boot_draw };

/* ---------------- credits ---------------- */
static uint32_t cred_t0;

static void cred_enter(void) { cred_t0 = sys_ms(); }

static void cred_event(const event_t *e)
{
  if (e->type == EV_KEY_DOWN) ui_goto(&page_home);              /* any key skips */
}

static void cred_tick(uint32_t now)
{
  if ((now - cred_t0) >= UI_CREDITS_MS) ui_goto(&page_home);
}

static void cred_draw(void)
{
  ui_bg(A_BG_BOOT, 0x14284Fu, 0x02040Au);
  const int cx = UI_W / 2;
  ui_text(cx,  52, 30, EVE_OPT_CENTER, C_WHITE, CREDIT_COURSE);
  ui_text(cx,  92, 28, EVE_OPT_CENTER, 0xA8C8FFu, CREDIT_COURSE_NAME);
  ui_rrect(cx - 120, 124, cx + 120, 126, 1, C_WHITE, 70);
  ui_text(cx, 160, 28, EVE_OPT_CENTER, C_GREY, CREDIT_PROJECT);
  ui_text(cx, 204, 31, EVE_OPT_CENTER, 0xFFD27Au, CREDIT_TITLE);
  ui_rrect(cx - 120, 246, cx + 120, 248, 1, C_WHITE, 70);
  ui_text(cx, 280, 27, EVE_OPT_CENTER, C_GREY, "By");
  ui_text(cx, 322, 30, EVE_OPT_CENTER, C_WHITE, CREDIT_NAME_1);
  ui_text(cx, 366, 30, EVE_OPT_CENTER, C_WHITE, CREDIT_NAME_2);
  ui_text(cx, 410, 30, EVE_OPT_CENTER, C_WHITE, CREDIT_NAME_3);
}

const page_t page_credits = { "credits", cred_enter, cred_event, cred_tick, cred_draw };
