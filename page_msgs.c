/* Messages: the inbox list and the message view. */
#include "contacts.h"
#include <string.h>
#include "ui.h"
#include "eve.h"
#include "keys.h"
#include "modem.h"
#include "sys_time.h"

#define ROWS     5
#define ROW_H    72
#define LIST_Y   104

static uint8_t  sel, top;
static int16_t  view_idx = -1;          /* modem storage index of the message being viewed */
static uint16_t view_scroll;
static uint32_t del_armed_t;            /* delete needs two presses within 3 s */
static bool     del_armed;

static bool confirm_delete(void)
{
  uint32_t now = sys_ms();
  if (del_armed && (now - del_armed_t) < 3000u) { del_armed = false; return true; }
  del_armed = true; del_armed_t = now;
  ui_toast("Press Delete again to delete");
  return false;
}

static void dot(int x, int y, int r, uint32_t rgb)
{
  eve_cmd(EVE_COLOR_RGB((rgb >> 16) & 255u, (rgb >> 8) & 255u, rgb & 255u));
  eve_cmd(EVE_POINT_SIZE(r * 16));
  eve_cmd(EVE_BEGIN(EVE_POINTS));
  eve_cmd(EVE_VERTEX(x, y));
  eve_cmd(EVE_END());
}

/* ---------------- inbox ---------------- */
static void list_enter(void) { del_armed = false; if (sel >= modem_sms_count()) sel = 0; }

static void list_event(const event_t *e)
{
  if (e->type == EV_SMS) { uint8_t n = modem_sms_count(); if (n && sel >= n) sel = (uint8_t)(n - 1u); return; }
  if (e->type != EV_KEY_DOWN) return;
  uint8_t n = modem_sms_count();
  switch (e->key) {
    case K_UP:    if (sel) sel--; break;
    case K_DOWN:  if (sel + 1u < n) sel++; break;
    case K_OK: case K_SOFT1:
      if (sel < n) { view_idx = modem_sms(sel)->idx; view_scroll = 0; modem_sms_mark_read(sel); ui_goto(&page_msg_view); }
      break;
    case K_SOFT2: ui_compose_start(0); ui_goto(&page_compose); break;
    case K_SOFT3: if (sel < n && confirm_delete()) { modem_sms_delete(sel); if (sel && sel >= modem_sms_count()) sel--; ui_toast("Deleted"); } break;
    case K_SOFT4: ui_goto(&page_home); break;
    default: break;
  }
  if (sel < top) top = sel;
  if (sel >= top + ROWS) top = (uint8_t)(sel - ROWS + 1u);
}

static void list_draw(void)
{
  static const softkey_t keys[4] = {
    { "Open", A_IC_MSG, C_GREEN }, { "New", A_IC_DIAL, C_ACCENT }, { "Delete", A_IC_DEL, C_RED }, { "Back", A_IC_BACK, C_WHITE },
  };
  const modem_info_t *m = modem_info();
  ui_bg(A_BG_DIAL, 0x101826u, 0x22324Au);
  ui_statusbar(true);
  ui_softkeys(keys);
  ui_text(30, 78, 30, EVE_OPT_CENTERY, C_WHITE, "Messages");
  uint8_t un = modem_sms_unread();
  if (un) { char b[12] = ""; str_cat_u(b, un); str_cat(b, " new"); ui_text(660, 80, 27, EVE_OPT_CENTERY | EVE_OPT_RIGHTX, C_ACCENT, b); }

  uint8_t n = modem_sms_count();
  if (!n) {
    const char *msg = (m->sim == SIM_ABSENT) ? "No SIM card" : (!modem_sms_loaded() ? "Loading messages..." : "No messages");
    ui_text(UI_CX, 250, 29, EVE_OPT_CENTER, C_GREY, msg);
    if (modem_sms_loaded()) ui_text(UI_CX, 296, 26, EVE_OPT_CENTER, C_DIM, "Press New (C2) to write one");
    return;
  }
  if (top + ROWS > n) top = (n > ROWS) ? (uint8_t)(n - ROWS) : 0u;
  for (uint8_t r = 0; r < ROWS && top + r < n; r++) {
    uint8_t i = (uint8_t)(top + r);
    const sms_t *s = modem_sms(i);
    int y0 = LIST_Y + r * ROW_H;
    if (i == sel) ui_rrect(20, y0 + 2, 664, y0 + ROW_H - 4, 12, C_ACCENT, 60);
    else ui_rrect(36, y0 + ROW_H - 3, 648, y0 + ROW_H - 2, 1, C_WHITE, 30);
    if (s->unread) dot(36, y0 + 24, 6, C_ACCENT);
    char t[24];
    ui_fmt_sms_time(t, s->time);
    int tw = ui_text_width(26, t, -1);
    ui_text(650, y0 + 22, 26, EVE_OPT_CENTERY | EVE_OPT_RIGHTX, C_GREY, t);
    ui_text_fit(54, y0 + 22, 600 - tw - 40, 28, EVE_OPT_CENTERY, s->unread ? C_WHITE : 0xD8DEEAu, contacts_name_for(s->from) ? contacts_name_for(s->from) : s->from);
    ui_text_fit(54, y0 + 50, 596, 26, EVE_OPT_CENTERY, s->unread ? 0xC8D2E4u : C_GREY, s->text);
  }
  if (n > ROWS) {                                  /* scroll bar */
    int h = (ROWS * ROW_H * ROWS) / n, y = LIST_Y + ((ROWS * ROW_H - h) * top) / (n - ROWS);
    ui_rrect(670, y, 676, y + h, 3, C_WHITE, 90);
  }
}

const page_t page_msgs = { "messages", list_enter, list_event, 0, list_draw };

/* ---------------- one message ---------------- */
static int find_view(void)
{
  for (uint8_t i = 0; i < modem_sms_count(); i++) if (modem_sms(i)->idx == view_idx) return i;
  return -1;
}

#define VIEW_LINES 8
static uint16_t view_total;

static void view_enter(void) { del_armed = false; }

static void view_event(const event_t *e)
{
  int i = find_view();
  if (e->type == EV_SMS && i < 0) { ui_goto(&page_msgs); return; }
  if (e->type != EV_KEY_DOWN || i < 0) return;
  const sms_t *s = modem_sms((uint8_t)i);
  switch (e->key) {
    case K_UP:   if (view_scroll) view_scroll--; break;
    case K_DOWN: if (view_scroll + VIEW_LINES < view_total) view_scroll++; break;
    case K_SOFT1: ui_compose_start(s->from); ui_goto(&page_compose); break;
    case K_SOFT2: case K_SPK:
      if (modem_dial(s->from, true)) ui_goto(&page_call); else ui_toast("Phone is busy");
      break;
    case K_SOFT3: if (confirm_delete()) { modem_sms_delete((uint8_t)i); ui_toast("Deleted"); ui_goto(&page_msgs); } break;
    case K_SOFT4: case K_LEFT: ui_goto(&page_msgs); break;
    default: break;
  }
}

static void view_draw(void)
{
  static const softkey_t keys[4] = {
    { "Reply", A_IC_MSG, C_GREEN }, { "Call", A_IC_CALL, C_GREEN }, { "Delete", A_IC_DEL, C_RED }, { "Back", A_IC_BACK, C_WHITE },
  };
  ui_bg(A_BG_DIAL, 0x101826u, 0x22324Au);
  ui_statusbar(true);
  ui_softkeys(keys);
  int i = find_view();
  if (i < 0) return;
  const sms_t *s = modem_sms((uint8_t)i);
  char t[24];
  ui_fmt_sms_time(t, s->time);
  ui_text_fit(30, 82, 620, 30, EVE_OPT_CENTERY, C_WHITE, contacts_name_for(s->from) ? contacts_name_for(s->from) : s->from);
  ui_text(30, 118, 26, EVE_OPT_CENTERY, C_GREY, t);
  ui_rrect(20, 140, 664, 460, 16, C_WHITE, 26);
  view_total = (uint16_t)ui_wrap(40, 156, 600, 28, 36, C_WHITE, s->text, 1000, 0, 0, 0);
  ui_wrap(40, 156, 600, 28, 36, C_WHITE, s->text, view_scroll, VIEW_LINES, 0, 0);
  if (view_total > VIEW_LINES) ui_text(650, 448, 26, EVE_OPT_RIGHTX | EVE_OPT_CENTERY, C_DIM, "UP / DOWN to scroll");
}

const page_t page_msg_view = { "message", view_enter, view_event, 0, view_draw };
