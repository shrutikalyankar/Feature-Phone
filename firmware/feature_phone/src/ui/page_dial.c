/* Dialer: digits are appended as they are pressed. SPEAKER (or Call / MENU OK) places the call. */
#include <string.h>
#include "ui.h"
#include "eve.h"
#include "keys.h"
#include "modem.h"
#include "sys_time.h"
#include "settings.h"

static const softkey_t dial_keys[4] = {
  { "Call",   A_IC_CALL,  C_GREEN },
  { "Delete", A_IC_DEL,   C_WHITE },
  { "Clear",  A_IC_CLEAR, C_WHITE },
  { "Back",   A_IC_BACK,  C_WHITE },
};

static void place_call(bool speaker)
{
  if (!ui_dial_number[0]) { ui_toast("Type a number first"); return; }
  if (modem_dial(ui_dial_number, speaker)) ui_goto(&page_call);
  else ui_toast("Phone is busy");
}

static void dial_event(const event_t *e)
{
  if (e->type != EV_KEY_DOWN) return;
  uint8_t k = e->key;
  size_t n = strlen(ui_dial_number);
  if (key_is_dialable(k)) {
    if (n < DIAL_MAX_DIGITS) { ui_dial_number[n] = key_char(k); ui_dial_number[n + 1] = 0; }
  }
  else if (k == K_SOFT2 || k == K_LEFT) { if (n) ui_dial_number[n - 1] = 0; }
  else if (k == K_SOFT3)                ui_dial_number[0] = 0;
  else if (k == K_SOFT4)                ui_goto(&page_home);
  else if (k == K_SPK)                  place_call(true);
  else if (k == K_SOFT1 || k == K_OK)   place_call(settings()->speaker != 0u);
}

static void dial_draw(void)
{
  ui_bg(A_BG_DIAL, 0x101826u, 0x22324Au);
  ui_statusbar(true);
  ui_softkeys(dial_keys);

  ui_text(UI_CX, 96, 28, EVE_OPT_CENTER, C_GREY, "Enter number");
  ui_rrect(30, 130, 650, 300, 20, C_WHITE, 30);

  size_t n = strlen(ui_dial_number);
  if (!n) {
    ui_text(UI_CX, 215, 31, EVE_OPT_CENTER, 0x6C7890u, "_");
  } else if (n <= 11) {
    ui_text(UI_CX, 215, ui_bigfont(33), EVE_OPT_CENTER, C_WHITE, ui_dial_number);
  } else if (n <= 18) {
    ui_text(UI_CX, 215, 31, EVE_OPT_CENTER, C_WHITE, ui_dial_number);
  } else {
    char b[24] = "...";
    str_cat(b, ui_dial_number + (n - 17));
    ui_text(UI_CX, 215, 31, EVE_OPT_CENTER, C_WHITE, b);
  }
  ui_text(UI_CX, 350, 28, EVE_OPT_CENTER, C_WHITE, "Press SPEAKER or Call to dial");
  ui_text(UI_CX, 390, 26, EVE_OPT_CENTER, C_GREY, "Delete: C2 or MENU left      Back: C4");
}

const page_t page_dial = { "dial", 0, dial_event, 0, dial_draw };
