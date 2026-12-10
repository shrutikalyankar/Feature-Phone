/* New message: step 1 the number, step 2 the text typed with multi-tap (like an old phone).
 *   2..9 letters (tap again within 0.9 s for the next letter), 0 space, 1 punctuation, # symbols
 *   * (or C3) changes the mode: Abc (capital after . ! ?) -> abc -> ABC -> 123 */
#include <string.h>
#include "ui.h"
#include "eve.h"
#include "keys.h"
#include "modem.h"
#include "sys_time.h"

#define MT_TIMEOUT_MS 900u
#define TEXT_LINES    7

static char     to[24];
static char     txt[SMS_TEXT_MAX + 1];
static uint8_t  step;                    /* 0 = number, 1 = text */
static uint8_t  mode;                    /* 0 Abc, 1 abc, 2 ABC, 3 123 */
static uint8_t  mt_key;                  /* key of the letter still being chosen, or K_NONE */
static uint8_t  mt_tap;
static uint32_t mt_t;
static bool     sending;

static const char *const mode_names[] = { "Abc", "abc", "ABC", "123" };

static const char *letters(uint8_t k)
{
  switch (k) {
    case K_1: return ".,?!'-@:1";
    case K_2: return "abc2";  case K_3: return "def3";
    case K_4: return "ghi4";  case K_5: return "jkl5";  case K_6: return "mno6";
    case K_7: return "pqrs7"; case K_8: return "tuv8";  case K_9: return "wxyz9";
    case K_0: return " 0";
    case K_HASH: return "#+*/=&()";
    default: return "";
  }
}

void ui_compose_start(const char *number)
{
  to[0] = 0;
  if (number) { strncpy(to, number, sizeof(to) - 1u); to[sizeof(to) - 1u] = 0; }
  txt[0] = 0;
  step = to[0] ? 1u : 0u;
  mode = 0;
  mt_key = K_NONE;
  sending = false;
}

static bool sentence_start(void)
{
  size_t n = strlen(txt);
  int i = (int)n - 1;
  while (i >= 0 && txt[i] == ' ') i--;
  return i < 0 || txt[i] == '.' || txt[i] == '!' || txt[i] == '?';
}

static char apply_case(char c, bool at_start)
{
  if (c < 'a' || c > 'z') return c;
  if (mode == 2 || (mode == 0 && at_start)) return (char)(c - 32);
  return c;
}

static void commit(void) { if (mt_key != K_NONE) { mt_key = K_NONE; ui_dirty(); } }

static void type_key(uint8_t k)
{
  size_t n = strlen(txt);
  uint32_t now = sys_ms();
  if (mode == 3 && k != K_HASH && k != K_1) {          /* 123 mode: digits as they are */
    commit();
    if (n < SMS_TEXT_MAX) { txt[n] = key_char(k); txt[n + 1] = 0; }
    return;
  }
  const char *set = letters(k);
  size_t len = strlen(set);
  if (!len) return;
  if (k == mt_key && (now - mt_t) < MT_TIMEOUT_MS && n) {   /* same key again: next letter */
    mt_tap = (uint8_t)((mt_tap + 1u) % len);
    txt[n - 1] = 0;
    txt[n - 1] = apply_case(set[mt_tap], sentence_start());
  } else {
    commit();
    if (n >= SMS_TEXT_MAX) { ui_toast("160 characters is the limit"); return; }
    mt_key = k; mt_tap = 0;
    bool st = sentence_start();
    txt[n] = apply_case(set[0], st);
    txt[n + 1] = 0;
  }
  mt_t = now;
}

static void backspace(char *s)
{
  size_t n = strlen(s);
  if (n) s[n - 1] = 0;
}

static void compose_event(const event_t *e)
{
  if (e->type == EV_SMS && sending) {
    if (e->arg == SMS_EV_SENT)   { sending = false; ui_toast("Message sent"); ui_goto(&page_msgs); }
    if (e->arg == SMS_EV_FAILED) { sending = false; ui_toast("Not sent - check the signal and try again"); }
    return;
  }
  if (e->type != EV_KEY_DOWN || sending) return;
  uint8_t k = e->key;

  if (step == 0) {
    size_t n = strlen(to);
    if (k >= K_0 && k <= K_9) { if (n < sizeof(to) - 1u) { to[n] = key_char(k); to[n + 1] = 0; } }
    else if (k == K_STAR)                 { if (!n) strcpy(to, "+"); }
    else if (k == K_SOFT2 || k == K_LEFT) backspace(to);
    else if (k == K_SOFT3)                to[0] = 0;
    else if (k == K_SOFT1 || k == K_OK || k == K_DOWN) { if (n) step = 1; else ui_toast("Type a number first"); }
    else if (k == K_SOFT4)                ui_goto(&page_msgs);
    return;
  }

  if (key_is_dialable(k) && k != K_STAR) type_key(k);
  else if (k == K_STAR || k == K_SOFT3)  { commit(); mode = (uint8_t)((mode + 1u) % 4u); }
  else if (k == K_SOFT2 || k == K_LEFT)  { mt_key = K_NONE; backspace(txt); }
  else if (k == K_RIGHT || k == K_OK)    commit();
  else if (k == K_UP)                    { commit(); step = 0; }
  else if (k == K_SOFT4)                 { commit(); step = 0; }
  else if (k == K_SOFT1) {
    commit();
    if (!txt[0]) { ui_toast("Type a message first"); return; }
    if (modem_sms_send(to, txt)) { sending = true; ui_toast("Sending..."); }
    else ui_toast("Still sending the last message");
  }
}

static void compose_tick(uint32_t now)
{
  if (mt_key != K_NONE && (now - mt_t) >= MT_TIMEOUT_MS) commit();
}

static void compose_draw(void)
{
  ui_bg(A_BG_DIAL, 0x101826u, 0x22324Au);
  ui_statusbar(true);

  if (step == 0) {
    static const softkey_t keys[4] = {
      { "Next", A_IC_MSG, C_GREEN }, { "Delete", A_IC_DEL, C_WHITE }, { "Clear", A_IC_CLEAR, C_WHITE }, { "Cancel", A_IC_BACK, C_WHITE },
    };
    ui_softkeys(keys);
    ui_text(UI_CX, 96, 28, EVE_OPT_CENTER, C_GREY, "New message to");
    ui_rrect(30, 130, 650, 300, 20, C_WHITE, 30);
    size_t n = strlen(to);
    if (!n) ui_text(UI_CX, 215, 31, EVE_OPT_CENTER, 0x6C7890u, "_");
    else ui_text(UI_CX, 215, (n <= 11) ? ui_bigfont(33) : 31, EVE_OPT_CENTER, C_WHITE, to);
    ui_text(UI_CX, 350, 28, EVE_OPT_CENTER, C_WHITE, "Type the number, then Next");
    ui_text(UI_CX, 390, 26, EVE_OPT_CENTER, C_GREY, "* gives +      Delete: C2 or MENU left");
    return;
  }

  softkey_t keys[4] = {
    { sending ? "Sending" : "Send", A_IC_MSG, sending ? C_GREY : C_GREEN },
    { "Delete", A_IC_DEL, C_WHITE },
    { mode_names[mode], NO_ICON, C_ACCENT },
    { "Back", A_IC_BACK, C_WHITE },
  };
  ui_softkeys(keys);

  char hdr[40] = "To: ";
  str_cat(hdr, to);
  ui_text_fit(30, 80, 420, 28, EVE_OPT_CENTERY, C_WHITE, hdr);
  char cnt[16] = "";
  str_cat_u(cnt, (uint32_t)strlen(txt)); str_cat(cnt, "/"); str_cat_u(cnt, SMS_TEXT_MAX);
  ui_text(650, 80, 26, EVE_OPT_CENTERY | EVE_OPT_RIGHTX, C_GREY, cnt);
  ui_rrect(470, 66, 540, 94, 8, C_ACCENT, 70);                                       /* typing mode */
  ui_text(505, 80, 26, EVE_OPT_CENTER, C_WHITE, mode_names[mode]);

  ui_rrect(20, 104, 664, 380, 16, C_WHITE, 28);
  int total = ui_wrap(38, 118, 608, 28, 36, C_WHITE, txt, 1000, 0, 0, 0);
  int first = (total > TEXT_LINES) ? total - TEXT_LINES : 0;
  int ex = 38, ey = 118;
  ui_wrap(38, 118, 608, 28, 36, C_WHITE, txt, first, TEXT_LINES, &ex, &ey);
  ui_rrect(ex + 1, ey + 2, ex + 4, ey + 28, 1, (mt_key != K_NONE) ? C_AMBER : C_WHITE, 255);   /* cursor */

  ui_text(UI_CX, 410, 26, EVE_OPT_CENTER, C_GREY, "2-9 letters (tap again for the next)   0 space   1 . , ? !");
  ui_text(UI_CX, 440, 26, EVE_OPT_CENTER, C_DIM, "* changes Abc / abc / ABC / 123      # symbols      UP: number");
}

const page_t page_compose = { "compose", 0, compose_event, compose_tick, compose_draw };
