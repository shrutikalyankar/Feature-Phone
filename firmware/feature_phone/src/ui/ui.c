#include "wallpaper.h"
#include <string.h>
#include "ui.h"
#include "eve.h"
#include "modem.h"
#include "battery.h"
#include "settings.h"
#include "rtt_min.h"
#include "sys_time.h"

#define UI_MIN_REDRAW_MS 40u

static bool          s_lcd;
static const page_t *s_page;
static bool          s_dirty;
static uint32_t      s_last_draw;
static char          s_toast[48];
static uint32_t      s_toast_t0;
static uint8_t       s_draw_fail;
static bool          s_romfont_ok = UI_USE_ROMFONT;
static uint8_t       s_romfont_mask;           /* ROM slots attached in the frame being built */
static uint32_t      s_bl_t0;
static uint8_t       s_bl;

char ui_dial_number[DIAL_MAX_DIGITS + 1];

void ui_dial_reset(char first)
{
  ui_dial_number[0] = first;
  ui_dial_number[1] = 0;
}

/* ---------------- engine ---------------- */
void ui_dirty(void) { s_dirty = true; }
const page_t *ui_page(void) { return s_page; }

void ui_goto(const page_t *p)
{
  if (!p) return;
  s_page = p;
  rtt_puts("[ui] -> "); rtt_puts(p->name); rtt_puts("\r\n");
  if (p->enter) p->enter();
  s_dirty = true;
}

void ui_toast(const char *msg)
{
  strncpy(s_toast, msg, sizeof(s_toast) - 1u);
  s_toast[sizeof(s_toast) - 1u] = 0;
  s_toast_t0 = sys_ms();
  s_dirty = true;
}

static void draw_toast(void)
{
  if (!s_toast[0]) return;
  ui_rrect(UI_CX - 230, 356, UI_CX + 230, 404, 16, 0x000000u, 210);
  ui_text(UI_CX, 380, 28, EVE_OPT_CENTER, C_WHITE, s_toast);
}

static void draw_frame(void)
{
  s_romfont_mask = 0;
  eve_dl_start();
  eve_cmd(EVE_CLEAR_COLOR_RGB(0, 0, 0));
  eve_cmd(EVE_CLEAR(1, 1, 1));
  s_page->draw();
  draw_toast();
  bool used_romfont = (s_romfont_mask != 0);
  if (eve_dl_swap()) { s_draw_fail = 0; return; }
  s_dirty = true;                               /* draw again next pass */
  if (++s_draw_fail >= 2 && used_romfont && s_romfont_ok) {
    s_romfont_ok = false;
    rtt_puts("[ui] display coprocessor faulted twice with the big ROM fonts: using font 31 from now on\r\n");
  } else {
    rtt_puts("[ui] display coprocessor fault - recovered\r\n");
  }
}

/* ---------------- font metrics ---------------- */
#define ROM_FONTROOT 0x2FFFFCu               /* address of the pointer to the ROM font table */
static uint8_t s_fw[6][128];                 /* glyph widths of fonts 26..31 */
static const uint8_t s_fh[6] = { 16, 20, 25, 28, 36, 49 };
static bool    s_fw_ok;

static void font_init(void)
{
  uint32_t base = eve_rd32(ROM_FONTROOT);
  if (base < 0x1E0000u || base > 0x2FF000u) { rtt_puts("[ui] font table not found, using estimates\r\n"); return; }
  for (int f = 26; f <= 31; f++) eve_ram_read(base + 148u * (uint32_t)(f - 16), s_fw[f - 26], 128);
  s_fw_ok = (s_fw[2]['W'] > 4 && s_fw[2]['W'] < 60);
  if (!s_fw_ok) rtt_puts("[ui] font widths look wrong, using estimates\r\n");
}

int ui_font_height(int font) { return (font >= 26 && font <= 31) ? s_fh[font - 26] : 20; }

int ui_text_width(int font, const char *s, int n)
{
  if (font < 26 || font > 31) font = 28;
  int w = 0;
  for (int i = 0; s[i] && (n < 0 || i < n); i++) {
    uint8_t c = (uint8_t)s[i];
    if (c >= 128) c = '?';
    w += s_fw_ok ? s_fw[font - 26][c] : (s_fh[font - 26] * 11) / 20;
  }
  return w;
}

int ui_wrap(int x, int y, int w, int font, int line_h, uint32_t rgb, const char *s,
            int first_line, int max_lines, int *end_x, int *end_y)
{
  char buf[200];
  int line = 0, ex = x, ey = y;
  const char *p = s;
  if (!*p) { if (end_x) *end_x = x; if (end_y) *end_y = y; return 1; }
  while (*p) {
    /* longest run that fits, broken at a space when possible */
    int n = 0, last_space = -1;
    while (p[n] && p[n] != '\n') {
      if (ui_text_width(font, p, n + 1) > w) break;
      if (p[n] == ' ') last_space = n;
      n++;
    }
    int take = n, next = n;
    if (p[n] && p[n] != '\n' && last_space > 0) { take = last_space; next = last_space + 1; }
    if (take == 0 && p[0] && p[0] != '\n') { take = 1; next = 1; }   /* a single glyph wider than the box */
    if (p[next] == '\n') next++;
    if (line >= first_line && line < first_line + max_lines) {
      int ly = y + (line - first_line) * line_h;
      int k = (take < (int)sizeof(buf) - 1) ? take : (int)sizeof(buf) - 1;
      memcpy(buf, p, (size_t)k); buf[k] = 0;
      if (k) ui_text(x, ly, font, 0, rgb, buf);
      ex = x + ui_text_width(font, p, take); ey = ly;
    }
    line++;
    p += next;
    if (!*p && next > take && p[-1] == ' ') {           /* text ends with a space that wrapped: cursor goes to the line start */
      if (line >= first_line && line < first_line + max_lines) { ex = x; ey = y + (line - first_line) * line_h; }
      line++;
    }
  }
  if (end_x) *end_x = ex;
  if (end_y) *end_y = ey;
  return line;
}

void ui_text_fit(int x, int y, int w, int font, uint16_t opt, uint32_t rgb, const char *s)
{
  char buf[64];
  int n = 0;
  while (s[n] && n < (int)sizeof(buf) - 4) n++;
  if (ui_text_width(font, s, n) <= w && !s[n]) { ui_text(x, y, font, opt, rgb, s); return; }
  int dots = ui_text_width(font, "...", -1);
  while (n > 0 && ui_text_width(font, s, n) + dots > w) n--;
  memcpy(buf, s, (size_t)n);
  strcpy(buf + n, "...");
  ui_text(x, y, font, opt, rgb, buf);
}

void ui_fmt_sms_time(char *dst, const char *t)
{
  static const char *const mon[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
  dst[0] = 0;
  if (strlen(t) < 14) return;
  int mo = (t[3] - '0') * 10 + (t[4] - '0'), d = (t[6] - '0') * 10 + (t[7] - '0');
  int h = (t[9] - '0') * 10 + (t[10] - '0'), mi = (t[12] - '0') * 10 + (t[13] - '0');
  if (mo < 1 || mo > 12) return;
  str_cat(dst, mon[mo - 1]); str_cat(dst, " "); str_cat_u(dst, (uint32_t)d); str_cat(dst, ", ");
  char tb[12]; const char *ap;
  ui_fmt_time(tb, (uint8_t)h, (uint8_t)mi, &ap);
  str_cat(dst, tb);
  if (ap[0]) { str_cat(dst, " "); str_cat(dst, ap); }
}

void ui_init(bool lcd_ok)
{
  s_lcd = lcd_ok;
  if (s_lcd) font_init();
  s_bl_t0 = sys_ms();
  ui_goto(&page_boot);
  if (s_lcd) { draw_frame(); s_dirty = false; s_last_draw = sys_ms(); }
}

void ui_task(void)
{
  uint32_t now = sys_ms();

  /* events -> page; a few are handled for every page */
  event_t e;
  while (ev_get(&e)) {
    if (e.type == EV_CALL && modem_info()->call == CALL_INCOMING && s_page != &page_call
        && s_page != &page_boot && s_page != &page_credits) ui_goto(&page_call);
    if (e.type == EV_SMS && e.arg == SMS_EV_NEW && s_page != &page_call && s_page != &page_boot && s_page != &page_credits
        && modem_sms_count() && modem_sms(0)->unread) {
      char t[48] = "New message from ";
      str_cat(t, modem_sms(0)->from);
      ui_toast(t);
    }
    if (s_page->event) s_page->event(&e);
    s_dirty = true;
  }
  if (s_page->tick) s_page->tick(now);
  if (s_toast[0] && (now - s_toast_t0) >= UI_TOAST_MS) { s_toast[0] = 0; s_dirty = true; }

  if (!s_lcd) return;

  /* backlight: wait for video, then fade in */
  uint8_t bl_target = settings()->brightness;
  if (s_bl != bl_target && (now - s_bl_t0) >= BL_DELAY_MS) {
    static uint32_t ramp;
    if ((now - ramp) >= 15u) {
      ramp = now;
      if (s_bl < bl_target) s_bl = (uint8_t)((s_bl + 4u > bl_target) ? bl_target : s_bl + 4u);
      else                  s_bl = (uint8_t)((s_bl < bl_target + 4u) ? bl_target : s_bl - 4u);
      eve_set_backlight(s_bl);
    }
  }

  if (s_dirty && (now - s_last_draw) >= UI_MIN_REDRAW_MS) {
    s_dirty = false;
    s_last_draw = now;
    draw_frame();
  }
}

/* ---------------- widgets ---------------- */
static void color(uint32_t rgb) { eve_cmd(EVE_COLOR_RGB((rgb >> 16) & 255u, (rgb >> 8) & 255u, rgb & 255u)); }

void ui_text(int x, int y, int font, uint16_t opt, uint32_t rgb, const char *s)
{
  color(rgb);
  eve_cmd_text((int16_t)x, (int16_t)y, (uint16_t)font, opt, s);
}

void ui_rrect(int x0, int y0, int x1, int y1, int r, uint32_t rgb, uint8_t alpha)
{
  color(rgb);
  eve_cmd(EVE_COLOR_A(alpha));
  if (r < 1) r = 1;
  eve_cmd(EVE_LINE_WIDTH(r * 16));              /* rectangle corners are rounded by the line width */
  eve_cmd(EVE_BEGIN(EVE_RECTS));
  eve_cmd(EVE_VERTEX(x0 + r, y0 + r));
  eve_cmd(EVE_VERTEX(x1 - r, y1 - r));
  eve_cmd(EVE_END());
  eve_cmd(EVE_COLOR_A(255));
  eve_cmd(EVE_LINE_WIDTH(16));
}

void ui_image(asset_id_t id, int x, int y, uint32_t tint, uint8_t alpha, uint8_t scale)
{
  const asset_t *a = asset(id);
  if (!a) return;
  if (scale < 1u) scale = 1u;
  uint32_t stride = (uint32_t)a->w * a->bpp2;
  uint32_t dw = (uint32_t)a->w * scale, dh = (uint32_t)a->h * scale;
  color(tint);
  eve_cmd(EVE_COLOR_A(alpha));
  eve_cmd(EVE_BITMAP_HANDLE(0));
  eve_cmd(EVE_BITMAP_SOURCE(a->addr));
  eve_cmd(EVE_BITMAP_LAYOUT(a->fmt, stride & 1023u, a->h & 511u));
  eve_cmd(EVE_BITMAP_LAYOUT_H(stride >> 10, a->h >> 9));
  if (scale > 1u) {
    eve_cmd(EVE_BITMAP_TRANSFORM_A(256u / scale));
    eve_cmd(EVE_BITMAP_TRANSFORM_E(256u / scale));
  }
  eve_cmd(EVE_BITMAP_SIZE(scale > 1u ? EVE_FILTER_BILINEAR : EVE_FILTER_NEAREST, 0, 0, dw & 511u, dh & 511u));
  eve_cmd(EVE_BITMAP_SIZE_H(dw, dh));
  eve_cmd(EVE_BEGIN(EVE_BITMAPS));
  eve_cmd(EVE_VERTEX(x, y));
  eve_cmd(EVE_END());
  if (scale > 1u) {
    eve_cmd(EVE_BITMAP_TRANSFORM_A(256));
    eve_cmd(EVE_BITMAP_TRANSFORM_E(256));
  }
  eve_cmd(EVE_COLOR_A(255));
}

int ui_bigfont(uint8_t slot)
{
  if (!s_romfont_ok || slot < 32u || slot > 34u) return 31;
  uint8_t handle = (uint8_t)(slot - 31u);       /* 32 -> 1, 33 -> 2, 34 -> 3 (handle 0 is used for pictures) */
  uint8_t bit = (uint8_t)(1u << handle);
  if (!(s_romfont_mask & bit)) { eve_cmd_romfont(handle, slot); s_romfont_mask |= bit; }
  return handle;
}

void ui_bg(asset_id_t id, uint32_t c0, uint32_t c1)
{
  if (id == A_BG_HOME && wallpaper_loaded()) wallpaper_draw();
  else if (asset(id)) ui_image(id, 0, 0, C_WHITE, 255, 4);
  else eve_cmd_gradient(0, 0, c0, UI_W, UI_H, c1);
}

void ui_fmt_time(char *dst, uint8_t h, uint8_t m, const char **ampm)
{
  dst[0] = 0;
  if (settings()->clock24) {
    str_cat_2d(dst, h);
    if (ampm) *ampm = "";
  } else {
    uint8_t h12 = (uint8_t)(h % 12u);
    if (h12 == 0) h12 = 12;
    str_cat_u(dst, h12);
    if (ampm) *ampm = (h < 12u) ? "AM" : "PM";
  }
  str_cat(dst, ":");
  str_cat_2d(dst, m);
}

static void draw_signal(int x, int base_y, const modem_info_t *m)
{
  bool nosim = (m->sim == SIM_ABSENT || m->sim == SIM_LOCKED);
  eve_cmd(EVE_LINE_WIDTH(16));
  eve_cmd(EVE_BEGIN(EVE_RECTS));
  for (int i = 0; i < 4; i++) {
    int h = 8 + i * 6;
    bool on = !nosim && i < m->bars;
    color(on ? C_WHITE : 0x5A6378u);
    eve_cmd(EVE_VERTEX(x + i * 10, base_y - h));
    eve_cmd(EVE_VERTEX(x + i * 10 + 6, base_y));
  }
  eve_cmd(EVE_END());
  if (nosim) {                                   /* red cross over the bars */
    color(C_RED);
    eve_cmd(EVE_LINE_WIDTH(40));
    eve_cmd(EVE_BEGIN(EVE_LINES));
    eve_cmd(EVE_VERTEX(x + 22, base_y - 24)); eve_cmd(EVE_VERTEX(x + 36, base_y - 10));
    eve_cmd(EVE_VERTEX(x + 36, base_y - 24)); eve_cmd(EVE_VERTEX(x + 22, base_y - 10));
    eve_cmd(EVE_END());
    eve_cmd(EVE_LINE_WIDTH(16));
  }
}

static void draw_battery(int x0, int y0)        /* 38 x 20 body + nub */
{
  int8_t pct = battery_percent();
  bool chg = battery_charging();
  int x1 = x0 + 38, y1 = y0 + 20;
  color(0xE0E6F0u);
  eve_cmd(EVE_LINE_WIDTH(24));
  eve_cmd(EVE_BEGIN(EVE_LINE_STRIP));
  eve_cmd(EVE_VERTEX(x0, y0)); eve_cmd(EVE_VERTEX(x1, y0)); eve_cmd(EVE_VERTEX(x1, y1));
  eve_cmd(EVE_VERTEX(x0, y1)); eve_cmd(EVE_VERTEX(x0, y0));
  eve_cmd(EVE_END());
  eve_cmd(EVE_LINE_WIDTH(16));
  eve_cmd(EVE_BEGIN(EVE_RECTS));
  eve_cmd(EVE_VERTEX(x1 + 2, y0 + 6)); eve_cmd(EVE_VERTEX(x1 + 5, y1 - 6));
  if (pct >= 0) {
    int w = (34 * pct) / 100;
    if (w < 2) w = 2;
    color(pct > 50 ? C_GREEN : pct > BATTERY_LOW_PERCENT ? C_AMBER : C_RED);
    eve_cmd(EVE_VERTEX(x0 + 3, y0 + 3)); eve_cmd(EVE_VERTEX(x0 + 2 + w, y1 - 3));
  }
  eve_cmd(EVE_END());
  if (chg) {                                     /* lightning bolt */
    int cx = x0 + 19, cy = y0 + 10;
    color(0x000000u);
    eve_cmd(EVE_LINE_WIDTH(56));
    eve_cmd(EVE_BEGIN(EVE_LINE_STRIP));
    eve_cmd(EVE_VERTEX(cx + 3, cy - 9)); eve_cmd(EVE_VERTEX(cx - 4, cy + 1)); eve_cmd(EVE_VERTEX(cx + 4, cy - 1)); eve_cmd(EVE_VERTEX(cx - 3, cy + 9));
    eve_cmd(EVE_END());
    color(0xFFE14Du);
    eve_cmd(EVE_LINE_WIDTH(28));
    eve_cmd(EVE_BEGIN(EVE_LINE_STRIP));
    eve_cmd(EVE_VERTEX(cx + 3, cy - 9)); eve_cmd(EVE_VERTEX(cx - 4, cy + 1)); eve_cmd(EVE_VERTEX(cx + 4, cy - 1)); eve_cmd(EVE_VERTEX(cx - 3, cy + 9));
    eve_cmd(EVE_END());
    eve_cmd(EVE_LINE_WIDTH(16));
  }
}

void ui_statusbar(bool show_time)
{
  const modem_info_t *m = modem_info();
  color(0x000000u);
  eve_cmd(EVE_COLOR_A(110));
  eve_cmd(EVE_BEGIN(EVE_RECTS));
  eve_cmd(EVE_VERTEX(0, 0)); eve_cmd(EVE_VERTEX(UI_W, UI_STATUS_H));
  eve_cmd(EVE_END());
  eve_cmd(EVE_COLOR_A(255));

  draw_signal(16, 36, m);

  const char *net; uint32_t ncol = C_WHITE;
  if (!m->powered)                       { net = "Modem off";        ncol = C_GREY; }
  else if (m->lost)                      { net = "Modem not responding"; ncol = C_RED; }
  else if (!m->alive)                    { net = "Starting modem..."; ncol = C_GREY; }
  else if (m->sim == SIM_ABSENT)         { net = "No SIM";           ncol = C_AMBER; }
  else if (m->sim == SIM_LOCKED)         { net = "SIM locked";       ncol = C_AMBER; }
  else if (m->op[0])                     { net = m->op; }
  else if (m->sim == SIM_READY)          { net = m->registered ? "Connected" : "Searching..."; ncol = C_GREY; }
  else                                   { net = "Checking SIM...";  ncol = C_GREY; }
  ui_text(66, 24, 28, EVE_OPT_CENTERY, ncol, net);
  if (m->lte && m->op[0]) ui_text(66 + ui_text_width(28, m->op, -1) + 12, 24, 26, EVE_OPT_CENTERY, C_ACCENT, "LTE");

  if (show_time) {
    phone_time_t t;
    if (modem_clock(&t)) {
      char b[12]; const char *ap;
      ui_fmt_time(b, t.hour, t.min, &ap);
      if (ap[0]) { str_cat(b, " "); str_cat(b, ap); }
      ui_text(UI_W / 2, 24, 28, EVE_OPT_CENTER, C_WHITE, b);
    }
  }

  int8_t pct = battery_percent();
  char p[8];
  if (pct >= 0) { u32_to_str(p, (uint32_t)pct); str_cat(p, "%"); } else strcpy(p, "--%");
  ui_text(716, 24, 28, EVE_OPT_CENTERY | EVE_OPT_RIGHTX, C_WHITE, p);
  draw_battery(726, 14);
}

void ui_softkeys(const softkey_t k[4])
{
  for (int i = 0; i < 4; i++) {
    int x0 = UI_SOFT_X0, x1 = UI_SOFT_X1, y0 = 58 + i * 104, y1 = y0 + 96;
    int cx = (x0 + x1) / 2;
    if (!k[i].label) { ui_rrect(x0, y0, x1, y1, 14, C_WHITE, 14); continue; }
    ui_rrect(x0, y0, x1, y1, 14, C_WHITE, 38);
    ui_rrect(x0, y0 + 30, x0 + 4, y1 - 30, 2, k[i].tint, 255);   /* small accent on the side nearest the button */
    if (k[i].icon != NO_ICON && asset(k[i].icon)) {
      ui_image(k[i].icon, cx - 28, y0 + 8, k[i].tint, 255, 1);
      ui_text(cx, y0 + 80, 26, EVE_OPT_CENTER, C_WHITE, k[i].label);
    } else {
      ui_text(cx, y0 + 48, 28, EVE_OPT_CENTER, k[i].tint, k[i].label);
    }
  }
}
