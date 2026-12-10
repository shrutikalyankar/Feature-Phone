/* Home: status bar, big clock and date, four soft keys. A number key or SPEAKER opens the dialer. */
#include "ui.h"
#include "eve.h"
#include "keys.h"
#include "modem.h"
#include "sys_time.h"

static const softkey_t home_keys[4] = {
  { "Dial",     A_IC_DIAL,     C_GREEN  },
  { "Contacts", A_IC_CONTACTS, C_ACCENT },
  { "Messages", A_IC_MSG,      C_AMBER  },
  { "Settings", A_IC_SETTINGS, C_GREY   },
};

static const char *const wdays[]  = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
static const char *const months[] = { "January", "February", "March", "April", "May", "June", "July",
                                      "August", "September", "October", "November", "December" };
static uint8_t last_min = 255;

static void home_enter(void) { last_min = 255; ui_dial_reset(0); }

static void home_event(const event_t *e)
{
  if (e->type != EV_KEY_DOWN) return;
  uint8_t k = e->key;
  if (key_is_dialable(k))           { ui_dial_reset(key_char(k)); ui_goto(&page_dial); }
  else if (k == K_SPK || k == K_SOFT1 || k == K_OK) { ui_dial_reset(0); ui_goto(&page_dial); }
  else if (k == K_SOFT2)            ui_goto(&page_contacts);
  else if (k == K_SOFT3)            ui_goto(&page_msgs);
  else if (k == K_SOFT4)            ui_goto(&page_settings);
}

static void home_tick(uint32_t now)
{
  (void)now;
  phone_time_t t;
  uint8_t m = modem_clock(&t) ? t.min : 254;
  if (m != last_min) { last_min = m; ui_dirty(); }
}

static void home_draw(void)
{
  ui_bg(A_BG_HOME, 0x0B1A3Au, 0x2A5298u);
  ui_statusbar(false);
  ui_softkeys(home_keys);
  uint8_t un = modem_sms_unread();                  /* unread badge on the Messages key */
  if (un) {
    int bx = UI_SOFT_X1 - 16, by = 58 + 2 * 104 + 16;
    eve_cmd(EVE_COLOR_RGB(0xFF, 0x45, 0x3A));
    eve_cmd(EVE_POINT_SIZE(15 * 16));
    eve_cmd(EVE_BEGIN(EVE_POINTS));
    eve_cmd(EVE_VERTEX(bx, by));
    eve_cmd(EVE_END());
    char b[4]; u32_to_str(b, un > 9 ? 9 : un);
    ui_text(bx, by, 27, EVE_OPT_CENTER, C_WHITE, b);
  }

  phone_time_t t;
  if (modem_clock(&t)) {
    char b[8]; const char *ap;
    ui_fmt_time(b, t.hour, t.min, &ap);
    int big = ui_bigfont(34);
    if (ap[0]) {
      ui_text(UI_CX + 70, 200, big, EVE_OPT_CENTERY | EVE_OPT_RIGHTX, C_WHITE, b);
      ui_text(UI_CX + 82, 226, 30, EVE_OPT_CENTERY, 0xC8D6F0u, ap);
    } else {
      ui_text(UI_CX, 200, big, EVE_OPT_CENTER, C_WHITE, b);
    }
    char d[40] = "";
    str_cat(d, wdays[t.wday]); str_cat(d, ", "); str_cat(d, months[t.month - 1u]); str_cat(d, " "); str_cat_u(d, t.day);
    ui_text(UI_CX, 296, 30, EVE_OPT_CENTER, 0xDCE6F8u, d);
  } else {
    ui_text(UI_CX, 200, ui_bigfont(34), EVE_OPT_CENTER, 0x8C9AB8u, "--:--");
    ui_text(UI_CX, 296, 28, EVE_OPT_CENTER, C_GREY, "Waiting for network time");
  }
  ui_text(UI_CX, 446, 26, EVE_OPT_CENTER, 0xA0AAC0u, "Press a number key to dial");
}

const page_t page_home = { "home", home_enter, home_event, home_tick, home_draw };
