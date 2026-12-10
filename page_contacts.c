/* Contacts list, filled from contacts.csv which arrives over Bluetooth (ble_upload.py).
 * UP/DOWN scroll, Call (C1) or OK puts the number in the dialer, Message (C2) starts a text, Back (C4). */
#include <string.h>
#include "ui.h"
#include "eve.h"
#include "keys.h"
#include "contacts.h"
#include "userfs.h"
#include "sys_time.h"

#define ROW_H   56
#define LIST_Y  92
#define VISIBLE 6

static uint16_t sel, top;
static bool     loaded_ok;

static void c_enter(void)
{
  loaded_ok = contacts_load();
  sel = top = 0;
}

static void c_event(const event_t *e)
{
  uint16_t n = contacts_count();
  if (e->type != EV_KEY_DOWN) return;
  switch (e->key) {
    case K_UP:   if (sel) sel--; break;
    case K_DOWN: if (sel + 1u < n) sel++; break;
    case K_SOFT1: case K_OK:
      if (n) {
        const contact_t *c = contacts_get(sel);
        ui_dial_reset(0);
        strncpy(ui_dial_number, c->number, DIAL_MAX_DIGITS);
        ui_dial_number[DIAL_MAX_DIGITS] = 0;
        ui_goto(&page_dial);
      }
      return;
    case K_SOFT2: if (n) ui_compose_start(contacts_get(sel)->number); return;
    case K_SOFT4: ui_goto(&page_home); return;
    default: return;
  }
  if (sel < top) top = sel;
  if (sel >= top + VISIBLE) top = (uint16_t)(sel - VISIBLE + 1u);
  ui_dirty();
}

static void c_draw(void)
{
  static const softkey_t keys[4] = {
    { "Call", A_IC_CALL, C_GREEN }, { "Message", A_IC_MSG, C_ACCENT }, { 0, NO_ICON, 0 }, { "Back", A_IC_BACK, C_WHITE },
  };
  uint16_t n = contacts_count();
  ui_bg(A_BG_DIAL, 0x101826u, 0x22324Au);
  ui_statusbar(true);
  ui_softkeys(keys);
  ui_text(30, 78, 30, EVE_OPT_CENTERY, C_WHITE, "Contacts");
  if (!n) {
    ui_text(UI_CX, 210, 29, EVE_OPT_CENTER, C_WHITE, loaded_ok ? "contacts.csv has no usable lines" : "No contacts yet");
    ui_text(UI_CX, 255, 26, EVE_OPT_CENTER, C_GREY, "Send contacts.csv over Bluetooth");
    ui_text(UI_CX, 285, 26, EVE_OPT_CENTER, C_GREY, "(see README_BLE.md)");
    return;
  }
  char b[16] = "";
  str_cat_u(b, (uint32_t)sel + 1u); str_cat(b, " / "); str_cat_u(b, n);
  ui_text(660, 80, 26, EVE_OPT_CENTERY | EVE_OPT_RIGHTX, C_DIM, b);
  for (uint16_t i = 0; i < VISIBLE && (uint16_t)(top + i) < n; i++) {
    uint16_t k = (uint16_t)(top + i);
    const contact_t *c = contacts_get(k);
    int y0 = LIST_Y + i * ROW_H;
    if (k == sel) ui_rrect(20, y0 + 2, 664, y0 + ROW_H - 2, 12, C_ACCENT, 60);
    else          ui_rrect(36, y0 + ROW_H - 2, 648, y0 + ROW_H - 1, 1, C_WHITE, 30);
    ui_text(40, y0 + 18, 29, EVE_OPT_CENTERY, C_WHITE, c->name);
    ui_text(40, y0 + 42, 26, EVE_OPT_CENTERY, C_GREY, c->number);
  }
  if (n > VISIBLE) {                                      /* scroll bar */
    int h = (VISIBLE * ROW_H - 8), th = h * VISIBLE / n; if (th < 20) th = 20;
    int ty = LIST_Y + 4 + (h - th) * top / (n - VISIBLE);
    ui_rrect(672, ty, 678, ty + th, 3, C_WHITE, 120);
  }
}

const page_t page_contacts = { "contacts", c_enter, c_event, 0, c_draw };
