/* Settings and About/status.
 * UP/DOWN pick a row, LEFT/RIGHT (or OK) change it, Back (C4) saves and returns. The values live in settings.c and take
 * effect at once: brightness, key lights, clock format, call volume and the speaker/handset default. */
#include <string.h>
#include "ui.h"
#include "eve.h"
#include "keys.h"
#include "modem.h"
#include "battery.h"
#include "settings.h"
#include "sys_time.h"
#include "ble.h"
#include "xfer.h"

enum { R_BRIGHT, R_VOLUME, R_AUDIO, R_CLOCK, R_KEYLED, R_BLE, R_ABOUT, R_RESET, R_COUNT };
#define ROW_H   44
#define LIST_Y  96

static uint8_t  sel;
static uint32_t reset_armed_t;
static bool     reset_armed;

static const char *const row_names[R_COUNT] = {
  "Screen brightness", "Call volume", "Answer / call with", "Clock", "Key lights", "Bluetooth", "About and status", "Restore defaults"
};
static const char *const keyled_names[KEY_LED_LEVELS] = { "Off", "Low", "Medium", "High" };

static void adjust(uint8_t row, int dir)             /* dir = +1 / -1 */
{
  settings_t *s = settings_edit();
  switch (row) {
    case R_BRIGHT: {
      int v = (int)s->brightness + dir * (int)BRIGHTNESS_STEP;
      if (v < (int)BRIGHTNESS_MIN) v = (int)BRIGHTNESS_MIN;
      if (v > (int)BRIGHTNESS_MAX) v = (int)BRIGHTNESS_MAX;
      s->brightness = (uint8_t)v;
      break;
    }
    case R_VOLUME: {
      int v = (int)s->volume + dir;
      if (v < 0) v = 0;
      if (v > (int)VOLUME_MAX) v = (int)VOLUME_MAX;
      s->volume = (uint8_t)v;
      modem_set_volume(s->volume);
      break;
    }
    case R_AUDIO:  s->speaker = (uint8_t)!s->speaker; break;
    case R_CLOCK:  s->clock24 = (uint8_t)!s->clock24; break;
    case R_KEYLED: s->key_led = (uint8_t)((s->key_led + KEY_LED_LEVELS + (uint8_t)dir) % KEY_LED_LEVELS); break;
    case R_BLE:    s->ble_on = (uint8_t)!s->ble_on; ble_set_enabled(s->ble_on != 0u); break;
    default: return;
  }
  settings_changed();
  ui_dirty();
}

static void leave(void)
{
  settings_save_now();
  ui_goto(&page_home);
}

static void settings_enter(void) { reset_armed = false; }

static void settings_event(const event_t *e)
{
  if (e->type != EV_KEY_DOWN) return;
  switch (e->key) {
    case K_UP:    if (sel) sel--; break;
    case K_DOWN:  if (sel + 1u < R_COUNT) sel++; break;
    case K_LEFT:  adjust(sel, -1); break;
    case K_RIGHT: adjust(sel, +1); break;
    case K_OK: case K_SOFT1:
      if (sel == R_ABOUT) ui_goto(&page_about);
      else if (sel == R_RESET) {
        uint32_t now = sys_ms();
        if (reset_armed && (now - reset_armed_t) < 3000u) { reset_armed = false; settings_defaults(); modem_set_volume(settings()->volume); ui_toast("Defaults restored"); }
        else { reset_armed = true; reset_armed_t = now; ui_toast("Press OK again to restore defaults"); }
      }
      else adjust(sel, +1);
      break;
    case K_SOFT4: leave(); break;
    default: break;
  }
  if (sel != R_RESET) reset_armed = false;
}

static void value_text(uint8_t row, char *b)
{
  const settings_t *s = settings();
  b[0] = 0;
  switch (row) {
    case R_BRIGHT: str_cat_u(b, (uint32_t)s->brightness * 100u / BRIGHTNESS_MAX); str_cat(b, " %"); break;
    case R_VOLUME: str_cat_u(b, s->volume); str_cat(b, " / 5"); break;
    case R_AUDIO:  str_cat(b, s->speaker ? "Speaker" : "Handset"); break;
    case R_CLOCK:  str_cat(b, s->clock24 ? "24-hour" : "12-hour"); break;
    case R_KEYLED: str_cat(b, keyled_names[s->key_led]); break;
    case R_BLE:    str_cat(b, !s->ble_on ? "Off" : ble_state() == BLE_CONNECTED ? "Connected" : "On"); break;
    default: break;
  }
}

static void settings_draw(void)
{
  static const softkey_t keys[4] = {
    { "Change", A_IC_SETTINGS, C_ACCENT }, { 0, NO_ICON, 0 }, { 0, NO_ICON, 0 }, { "Back", A_IC_BACK, C_WHITE },
  };
  ui_bg(A_BG_DIAL, 0x101826u, 0x22324Au);
  ui_statusbar(true);
  ui_softkeys(keys);
  ui_text(30, 78, 30, EVE_OPT_CENTERY, C_WHITE, "Settings");
  ui_text(660, 80, 26, EVE_OPT_CENTERY | EVE_OPT_RIGHTX, C_DIM, "Up/Down: select   Left/Right: change");

  for (uint8_t r = 0; r < R_COUNT; r++) {
    int y0 = LIST_Y + r * ROW_H, yc = y0 + ROW_H / 2;
    if (r == sel) ui_rrect(20, y0 + 2, 664, y0 + ROW_H - 2, 12, C_ACCENT, 60);
    else          ui_rrect(36, y0 + ROW_H - 2, 648, y0 + ROW_H - 1, 1, C_WHITE, 30);
    ui_text(40, yc, 28, EVE_OPT_CENTERY, (r == sel) ? C_WHITE : 0xD8DEEAu, row_names[r]);
    if (r == R_ABOUT) { ui_text(646, yc, 28, EVE_OPT_CENTERY | EVE_OPT_RIGHTX, C_GREY, ">"); continue; }
    if (r == R_RESET) continue;
    char v[16];
    value_text(r, v);
    if (r == R_BRIGHT) {                                   /* a small bar as well */
      int w = (int)(((uint32_t)settings()->brightness * 150u) / BRIGHTNESS_MAX);
      ui_rrect(330, yc - 5, 480, yc + 5, 5, C_WHITE, 50);
      ui_rrect(330, yc - 5, 330 + (w < 10 ? 10 : w), yc + 5, 5, C_ACCENT, 255);
    }
    ui_text(646, yc, 28, EVE_OPT_CENTERY | EVE_OPT_RIGHTX, (r == sel) ? C_WHITE : C_GREY, v);
    if (r == sel) { ui_text(500, yc, 28, EVE_OPT_CENTER, C_ACCENT, "<"); ui_text(656, yc, 28, EVE_OPT_CENTER, C_ACCENT, ">"); }
  }
}

const page_t page_settings = { "settings", settings_enter, settings_event, 0, settings_draw };

/* ---------------- About and status ---------------- */
static uint32_t last_sec_about;

static void about_enter(void) { last_sec_about = 0xFFFFFFFFu; }

static void about_event(const event_t *e)
{
  if (e->type == EV_KEY_DOWN && (e->key == K_SOFT4 || e->key == K_LEFT || e->key == K_OK)) ui_goto(&page_settings);
}

static void about_tick(uint32_t now)
{
  uint32_t s = xfer_active() ? now / 250u : now / 1000u;       /* faster refresh while a file arrives */
  if (s != last_sec_about) { last_sec_about = s; ui_dirty(); }
}

static void row(int y, const char *label, const char *value, uint32_t col)
{
  ui_text(40, y, 27, EVE_OPT_CENTERY, C_GREY, label);
  ui_text(646, y, 27, EVE_OPT_CENTERY | EVE_OPT_RIGHTX, col, value);
}

static void about_draw(void)
{
  static const softkey_t keys[4] = {
    { 0, NO_ICON, 0 }, { 0, NO_ICON, 0 }, { 0, NO_ICON, 0 }, { "Back", A_IC_BACK, C_WHITE },
  };
  const modem_info_t *m = modem_info();
  char b[48];
  ui_bg(A_BG_DIAL, 0x101826u, 0x22324Au);
  ui_statusbar(true);
  ui_softkeys(keys);
  ui_text(30, 78, 30, EVE_OPT_CENTERY, C_WHITE, "About and status");

  int y = 118;
  const int dy = 34;
  row(y, "Modem", m->lost ? "Not answering" : m->ready ? "Running" : m->alive ? "Starting" : m->powered ? "Booting" : "Off",
      (m->ready && !m->lost) ? C_GREEN : C_AMBER); y += dy;
  row(y, "SIM", m->sim == SIM_READY ? "Ready" : m->sim == SIM_ABSENT ? "Not inserted" : m->sim == SIM_LOCKED ? "Needs a PIN"
                : m->sim == SIM_ERROR ? "Error" : "Checking...", m->sim == SIM_READY ? C_GREEN : C_AMBER); y += dy;
  b[0] = 0;
  if (m->registered) { str_cat(b, m->op[0] ? m->op : "Registered"); str_cat(b, m->lte ? "  LTE" : ""); }
  else str_cat(b, "Not registered");
  row(y, "Network", b, m->registered ? C_WHITE : C_AMBER); y += dy;
  b[0] = 0;
  if (m->rssi == 99u) str_cat(b, "Unknown");
  else { str_cat(b, "-"); str_cat_u(b, 113u - 2u * m->rssi); str_cat(b, " dBm  ("); str_cat_u(b, m->bars); str_cat(b, "/4)"); }
  row(y, "Signal", b, C_WHITE); y += dy;
  b[0] = 0;
  if (battery_percent() >= 0) { str_cat_u(b, battery_mv()); str_cat(b, " mV  "); str_cat_u(b, (uint32_t)battery_percent()); str_cat(b, " %"); }
  else str_cat(b, "--");
  if (battery_charging()) str_cat(b, "  charging");
  row(y, "Battery", b, C_WHITE); y += dy;
  phone_time_t t;
  b[0] = 0;
  if (modem_clock(&t)) {
    const char *ap; char tb[8];
    ui_fmt_time(tb, t.hour, t.min, &ap);
    str_cat(b, tb); if (ap[0]) { str_cat(b, " "); str_cat(b, ap); }
  } else str_cat(b, "Not set yet");
  row(y, "Network time", b, C_WHITE); y += dy;
  b[0] = 0;
  if (xfer_active()) { str_cat(b, "Receiving "); str_cat(b, xfer_name()); str_cat(b, " "); str_cat_u(b, xfer_percent()); str_cat(b, " %"); }
  else if (!settings()->ble_on) str_cat(b, "Off");
  else if (ble_state() == BLE_CONNECTED) str_cat(b, "Connected");
  else if (ble_state() == BLE_ADVERTISING) str_cat(b, ble_name());
  else str_cat(b, "Starting...");
  row(y, "Bluetooth", b, ble_state() == BLE_CONNECTED ? C_GREEN : C_WHITE); y += dy;
  uint32_t up = sys_ms() / 1000u;
  b[0] = 0;
  str_cat_u(b, up / 3600u); str_cat(b, ":"); str_cat_2d(b, (up / 60u) % 60u); str_cat(b, ":"); str_cat_2d(b, up % 60u);
  row(y, "Running for", b, C_WHITE); y += dy + 10;
  ui_text(UI_CX, y, 27, EVE_OPT_CENTER, C_WHITE, CREDIT_TITLE); y += 32;
  ui_text(UI_CX, y, 26, EVE_OPT_CENTER, C_GREY, CREDIT_COURSE "  " CREDIT_PROJECT);
}

const page_t page_about = { "about", about_enter, about_event, about_tick, about_draw };
