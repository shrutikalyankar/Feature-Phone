/* Call screen: outgoing (dialing / ringing / connected), incoming, and the "call ended" message. */
#include "contacts.h"
#include <string.h>
#include "ui.h"
#include "eve.h"
#include "keys.h"
#include "modem.h"
#include "sys_time.h"
#include "settings.h"

static const softkey_t keys_incoming[4] = {
  { "Answer", A_IC_CALL, C_GREEN }, { 0, NO_ICON, 0 }, { 0, NO_ICON, 0 }, { "Reject", A_IC_END, C_RED },
};
static const softkey_t keys_none[4] = { { 0, NO_ICON, 0 }, { 0, NO_ICON, 0 }, { 0, NO_ICON, 0 }, { 0, NO_ICON, 0 } };

static uint32_t last_sec;

static bool in_call(const modem_info_t *m)
{
  return m->call == CALL_DIALING || m->call == CALL_ALERTING || m->call == CALL_ACTIVE;
}

static void call_enter(void) { last_sec = 0xFFFFFFFFu; }

static void leave(void)
{
  keys_led_hold(K_SPK, false);
  modem_call_clear();
  ui_goto(&page_home);
}

static void call_event(const event_t *e)
{
  const modem_info_t *m = modem_info();
  if (e->type == EV_CALL && m->call == CALL_IDLE) { leave(); return; }
  if (e->type != EV_KEY_DOWN) return;
  uint8_t k = e->key;

  switch (m->call) {
    case CALL_INCOMING:
      if (k == K_SPK)                       modem_answer(true);
      else if (k == K_SOFT1 || k == K_OK)   modem_answer(settings()->speaker != 0u);
      else if (k == K_SOFT4)                modem_hangup();
      break;
    case CALL_DIALING: case CALL_ALERTING: case CALL_ACTIVE:
      if (k == K_SOFT4 || k == K_SPK)       modem_hangup();          /* desk phone: SPEAKER again hangs up */
      else if (k == K_SOFT1)                modem_set_speaker(!m->speaker);
      else if (k == K_SOFT2)                modem_set_mute(!m->muted);
      else if (k == K_VOLUP && m->volume < 5u) modem_set_volume((uint8_t)(m->volume + 1u));
      else if (k == K_VOLDN && m->volume > 0u) modem_set_volume((uint8_t)(m->volume - 1u));
      else if (key_is_dialable(k) && m->call == CALL_ACTIVE) modem_dtmf(key_char(k));
      break;
    case CALL_ENDED:
      leave();
      break;
    default:
      break;
  }
}

static void call_tick(uint32_t now)
{
  const modem_info_t *m = modem_info();
  keys_led_hold(K_SPK, in_call(m) && m->speaker);
  if (m->call == CALL_ACTIVE) {
    uint32_t s = (now - m->call_t0) / 1000u;
    if (s != last_sec) { last_sec = s; ui_dirty(); }
  } else if (m->call == CALL_ENDED) {
    if ((now - m->call_ended_ms) >= UI_CALL_END_SHOW_MS) leave();
  } else if (m->call == CALL_IDLE) {
    leave();
  }
}

static void call_draw(void)
{
  const modem_info_t *m = modem_info();
  ui_bg(A_BG_CALL, 0x0B2A26u, 0x061614u);
  ui_statusbar(true);

  const char *state = "";
  uint32_t scol = C_GREY;
  switch (m->call) {
    case CALL_DIALING:  state = "Calling...";    break;
    case CALL_ALERTING: state = "Ringing...";    break;
    case CALL_ACTIVE:   state = "Connected";     scol = C_GREEN; break;
    case CALL_INCOMING: state = "Incoming call"; scol = C_GREEN; break;
    case CALL_ENDED:
      scol = C_RED;
      switch (m->end_reason) {
        case END_BUSY:      state = "Line busy";   break;
        case END_NO_ANSWER: state = "No answer";   break;
        case END_FAILED:    state = "Call failed"; break;
        case END_NO_SIM:    state = "No SIM card"; break;
        default:            state = "Call ended";  scol = C_GREY; break;
      }
      break;
    default: break;
  }
  ui_text(UI_CX, 112, 30, EVE_OPT_CENTER, scol, state);

  const char *num = m->number[0] ? m->number : "Unknown number";
  const char *who = m->number[0] ? contacts_name_for(m->number) : 0;
  if (who) {                                              /* contact: name big, number small underneath */
    ui_text_fit(60, 190, 560, ui_bigfont(33), EVE_OPT_CENTER, C_WHITE, who);
    ui_text(UI_CX, 246, 28, EVE_OPT_CENTER, C_GREY, num);
  } else {
    size_t n = strlen(num);
    ui_text(UI_CX, 200, (n <= 11) ? ui_bigfont(33) : 31, EVE_OPT_CENTER, C_WHITE, num);
  }

  if (m->call == CALL_ACTIVE) {
    uint32_t s = (sys_ms() - m->call_t0) / 1000u;
    char b[12] = "";
    if (s >= 3600u) { str_cat_u(b, s / 3600u); str_cat(b, ":"); }
    str_cat_2d(b, (s / 60u) % 60u); str_cat(b, ":"); str_cat_2d(b, s % 60u);
    ui_text(UI_CX, 290, 31, EVE_OPT_CENTER, C_WHITE, b);
  }

  if (in_call(m)) {
    char info[48] = "";
    str_cat(info, m->speaker ? "Speaker" : "Handset");
    if (m->muted) str_cat(info, "   |   Muted");
    str_cat(info, "   |   Volume "); str_cat_u(info, m->volume);
    ui_text(UI_CX, 360, 27, EVE_OPT_CENTER, 0xC0CCE0u, info);
    ui_text(UI_CX, 400, 26, EVE_OPT_CENTER, C_GREY, "SPEAKER or End hangs up");

    softkey_t k[4] = {
      { m->speaker ? "Handset" : "Speaker", A_IC_SPK, C_ACCENT },
      { m->muted ? "Unmute" : "Mute",       A_IC_MUTE, m->muted ? C_AMBER : C_WHITE },
      { 0, NO_ICON, 0 },
      { "End", A_IC_END, C_RED },
    };
    ui_softkeys(k);
  } else if (m->call == CALL_INCOMING) {
    ui_text(UI_CX, 330, 27, EVE_OPT_CENTER, C_GREY, "SPEAKER answers on the speaker phone");
    ui_softkeys(keys_incoming);
  } else {
    ui_softkeys(keys_none);
  }
}

const page_t page_call = { "call", call_enter, call_event, call_tick, call_draw };
