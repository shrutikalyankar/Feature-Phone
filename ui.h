#ifndef UI_PAGE_ENGINE_H
#define UI_PAGE_ENGINE_H
#include <stdbool.h>
#include <stdint.h>
#include "events.h"
#include "assets.h"
#include "config.h"

/* ---------------- page state machine ----------------
 * Every screen is a page_t in its own page_*.c file. The engine sends it events, calls tick() every pass,
 * and calls draw() whenever ui_dirty() was requested (drawing is a BT815 display list, nothing is kept in MCU RAM).
 * To add a screen: write page_x.c with a page_t, declare it below, and ui_goto(&page_x) from another page. */
typedef struct {
  const char *name;
  void (*enter)(void);                 /* optional */
  void (*event)(const event_t *e);     /* optional */
  void (*tick)(uint32_t now_ms);       /* optional */
  void (*draw)(void);
} page_t;

extern const page_t page_boot, page_credits, page_home, page_dial, page_call;
extern const page_t page_msgs, page_msg_view, page_compose;
extern const page_t page_settings, page_about, page_contacts;

void          ui_init(bool lcd_ok);
void          ui_task(void);
void          ui_goto(const page_t *p);
const page_t *ui_page(void);
void          ui_dirty(void);
void          ui_toast(const char *msg);

/* ---------------- layout ---------------- */
#define UI_W          800
#define UI_H          480
#define UI_STATUS_H   48
#define UI_CX         340              /* centre of the content area (left of the soft keys) */
#define UI_SOFT_X0    690
#define UI_SOFT_X1    792

/* colours 0xRRGGBB */
#define C_WHITE   0xFFFFFFu
#define C_GREY    0x9AA4B8u
#define C_DIM     0x5C6680u
#define C_ACCENT  0x6FB6FFu
#define C_GREEN   0x34C759u
#define C_RED     0xFF453Au
#define C_AMBER   0xFFB020u

/* ---------------- widgets ---------------- */
typedef struct { const char *label; asset_id_t icon; uint32_t tint; } softkey_t;   /* label NULL = unused key */
#define NO_ICON A_COUNT

void ui_bg(asset_id_t id, uint32_t c0, uint32_t c1);          /* picture from the MMC, or a gradient c0 -> c1 */
void ui_statusbar(bool show_time);
void ui_softkeys(const softkey_t k[4]);
void ui_text(int x, int y, int font, uint16_t opt, uint32_t rgb, const char *s);
void ui_rrect(int x0, int y0, int x1, int y1, int r, uint32_t rgb, uint8_t alpha);
void ui_image(asset_id_t id, int x, int y, uint32_t tint, uint8_t alpha, uint8_t scale);
int  ui_bigfont(uint8_t rom_slot);                            /* 32..34 -> font handle for ui_text (31 if disabled) */
void ui_fmt_time(char *dst, uint8_t h, uint8_t m, const char **ampm);

/* text measuring (ROM fonts 26..31, widths read from the BT815 ROM at start-up) */
int  ui_text_width(int font, const char *s, int n);           /* n < 0 = whole string */
int  ui_font_height(int font);
/* word-wrapped text in a box w pixels wide, starting at wrapped line first_line, at most max_lines lines.
 * Returns the total number of wrapped lines; *end_x / *end_y (optional) get where the text ends (for a cursor). */
int  ui_wrap(int x, int y, int w, int font, int line_h, uint32_t rgb, const char *s,
             int first_line, int max_lines, int *end_x, int *end_y);
/* "26/12/08,20:30:15-28" -> "Dec 8, 8:30 PM" */
void ui_fmt_sms_time(char *dst, const char *scts);
/* one line, cut with "..." to fit w pixels */
void ui_text_fit(int x, int y, int w, int font, uint16_t opt, uint32_t rgb, const char *s);

/* number being typed in the dialer (shared by home -> dial -> call) */
extern char ui_dial_number[DIAL_MAX_DIGITS + 1];
void ui_dial_reset(char first);                               /* first = 0 for an empty number */
void ui_compose_start(const char *number);                    /* new message; number = NULL to ask for it */

#endif
