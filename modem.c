/* SIM7600NA-H driver for the phone UI.
 *
 *  power-up  : PD00 3.8 V rail on, wait PG (PD01), PWRKEY (PA06) pulse 600 ms
 *  start-up  : listen; after "RDY" (or MODEM_BOOT_WAIT_MS) send "AT" once a second until "OK"
 *  then      : start-up commands (echo off, verbose errors, caller ID, call-state reports, network time, ...)
 *  idle      : one quiet status query per MODEM_POLL_MS: CPIN, CSQ, CREG, CEREG, COPS, CCLK
 *
 * One command is in flight at a time (queue of Q_LEN). EVERY line the modem sends, solicited or not, goes through
 * parse_line(), so a reply updates modem_info() no matter who asked for it. */
#include <string.h>
#include "modem.h"
#include "config.h"
#include "em_gpio.h"
#include "uart_modem.h"
#include "rtt_min.h"
#include "audio.h"
#include "lp5030.h"
#include "events.h"
#include "sys_time.h"
#include "settings.h"

#define PG_TIMEOUT_MS     300u
#define VBAT_SETTLE_MS    500u
#define PWRKEY_PULSE_MS   600u
#define PROBE_PERIOD_MS   1000u
#define CMD_TIMEOUT_MS    5000u
#define DIAL_TIMEOUT_MS   30000u
#define NET_LED_OUT       16u          /* NETWORK_CON_INDICATOR = LP5030 OUT16 */
#define NET_LED_LEVEL     0xC0u
/* codec tuning applied at the start of every call (the modem resets the NAU8810 when a call ends) */
#define AUDIO_MIC_PGAGAIN 0x010u       /* reg 0x2D [5:0]: 0x010 = 0 dB, 0x3F = +35.25 dB */
#define AUDIO_SPK_GAIN    0x039u       /* reg 0x36 [5:0]: 0x039 = 0 dB */

static modem_info_t mi;

/* ---------------- command queue ---------------- */
#define Q_LEN    24u
#define F_QUIET  0x01u                 /* periodic poll: not printed unless MODEM_LOG_POLLS */
#define F_DIAL   0x02u                 /* ATD: an error ends the call */
#define F_HANGUP 0x04u                 /* AT+CHUP: when it finishes, the call is over */
#define F_PROBE  0x08u                 /* start-up "AT" */
#define F_SMSLST 0x10u                 /* AT+CMGL: rebuild the inbox */
#define F_SMSSND 0x20u                 /* AT+CMGS: send the body at the "> " prompt */

typedef struct { char cmd[48]; uint8_t flags; } qent_t;

static qent_t   q[Q_LEN];
static uint8_t  q_head, q_tail;
static bool     busy;
static qent_t   cur;
static uint32_t cur_t0;

static bool q_empty(void) { return q_head == q_tail; }

/* SMS state (the SMS section is further down) */
static void sms_list_begin(void);
static void sms_list_end(bool ok);
static void sms_send_done(bool ok);

static bool q_push(const char *cmd, uint8_t flags, bool front)
{
  uint8_t next = (uint8_t)((q_tail + 1u) % Q_LEN);
  if (next == q_head) { rtt_puts("[modem] command queue full, dropped: "); rtt_puts(cmd); rtt_puts("\r\n"); return false; }
  qent_t *e;
  if (front) { q_head = (uint8_t)((q_head + Q_LEN - 1u) % Q_LEN); e = &q[q_head]; }
  else       { e = &q[q_tail]; q_tail = next; }
  strncpy(e->cmd, cmd, sizeof(e->cmd) - 1u);
  e->cmd[sizeof(e->cmd) - 1u] = 0;
  e->flags = flags;
  return true;
}

static bool log_this(uint8_t flags) { return !(flags & F_QUIET) || MODEM_LOG_POLLS; }

static void q_send_next(void)
{
  if (busy || q_empty()) return;
  cur = q[q_head];
  q_head = (uint8_t)((q_head + 1u) % Q_LEN);
  if (!cur.cmd[0]) return;                       /* entry cancelled (e.g. an ATD removed by hang-up) */
  busy = true;
  cur_t0 = sys_ms();
  if (cur.flags & F_SMSLST) sms_list_begin();
  if (log_this(cur.flags)) { rtt_puts(">> "); rtt_puts(cur.cmd); rtt_puts("\r\n"); }
  uart_modem_puts(cur.cmd);
  uart_modem_putc('\r');
}

/* ---------------- small parsing helpers ---------------- */
static bool starts(const char *s, const char *p) { return strncmp(s, p, strlen(p)) == 0; }

static int to_int(const char *s)
{
  while (*s == ' ') s++;
  int sign = 1, v = 0; bool any = false;
  if (*s == '-') { sign = -1; s++; } else if (*s == '+') s++;
  while (*s >= '0' && *s <= '9') { v = v * 10 + (*s - '0'); s++; any = true; }
  return any ? sign * v : -1;
}

/* split "a,b,"c,d",e" on commas outside quotes; modifies s */
static int split(char *s, char *f[], int max)
{
  int n = 0; bool inq = false;
  f[n++] = s;
  for (; *s; s++) {
    if (*s == '"') inq = !inq;
    else if (*s == ',' && !inq) { *s = 0; if (n < max) f[n++] = s + 1; else break; }
  }
  return n;
}

static void unquote(char *dst, const char *s, unsigned n)
{
  while (*s == ' ') s++;
  if (*s == '"') s++;
  unsigned i = 0;
  while (*s && *s != '"' && i + 1u < n) dst[i++] = *s++;
  dst[i] = 0;
}

/* ---------------- clock ---------------- */
static uint8_t  c_yy, c_mo, c_dd;
static uint32_t c_sod;                 /* seconds of day at c_ms */
static uint32_t c_ms;

static uint8_t weekday(int y, int m, int d)      /* 0 = Sunday (Sakamoto) */
{
  static const int t[] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
  if (m < 3) y -= 1;
  return (uint8_t)((y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7);
}

bool modem_clock(phone_time_t *t)
{
  if (!mi.time_valid) return false;
  uint32_t sod = c_sod + (sys_ms() - c_ms) / 1000u;
  sod %= 86400u;                                 /* date catches up at the next AT+CCLK read (a few seconds) */
  t->year = (uint16_t)(2000u + c_yy); t->month = c_mo; t->day = c_dd;
  t->hour = (uint8_t)(sod / 3600u); t->min = (uint8_t)((sod / 60u) % 60u); t->sec = (uint8_t)(sod % 60u);
  t->wday = weekday(t->year, t->month, t->day);
  return true;
}

/* "+CCLK: "24/12/07,04:30:12-28"" */
static void parse_cclk(const char *p)
{
  const char *s = strchr(p, '"');
  if (!s) return;
  s++;
  int yy = to_int(s), mo = to_int(s + 3), dd = to_int(s + 6), hh = to_int(s + 9), mi_ = to_int(s + 12), ss = to_int(s + 15);
  if (yy < 0 || mo < 1 || mo > 12 || dd < 1 || dd > 31 || hh < 0 || hh > 23 || mi_ < 0 || mi_ > 59 || ss < 0 || ss > 59) return;
  bool valid = (yy >= 24 && yy < 70);           /* the module's RTC starts at 1980 or 1970 until the network sets it */
  bool was = mi.time_valid;
  c_yy = (uint8_t)yy; c_mo = (uint8_t)mo; c_dd = (uint8_t)dd;
  c_sod = (uint32_t)hh * 3600u + (uint32_t)mi_ * 60u + (uint32_t)ss;
  c_ms = sys_ms();
  mi.time_valid = valid;
  if (valid != was) { rtt_puts(valid ? "[modem] clock set by the network\r\n" : "[modem] clock not set yet\r\n"); }
  ev_post(EV_TIME, 0, 0);
}

/* ---------------- call state ---------------- */
static const char *const call_names[] = { "idle", "dialing", "ringing", "connected", "incoming", "ended" };

static void codec_setup(void)            /* the modem has just configured the NAU8810 for the call; apply our gains */
{
  q_push(audio_read_cmd(NAU_REG_PGAGAIN), 0, false);
  q_push(audio_write_cmd(NAU_REG_PGAGAIN, AUDIO_MIC_PGAGAIN), 0, false);
  q_push(audio_write_cmd(NAU_REG_SPKGAIN, AUDIO_SPK_GAIN), 0, false);
}

static void call_set(call_state_t st, end_reason_t why)
{
  if (st == CALL_ENDED && (mi.call == CALL_IDLE || mi.call == CALL_ENDED)) return;
  if (mi.call == st) return;
  if (st == CALL_ACTIVE) { mi.call_t0 = sys_ms(); codec_setup(); }
  if (st == CALL_ENDED)  { mi.end_reason = why; mi.call_ended_ms = sys_ms(); }
  mi.call = st;
  rtt_puts("[call] "); rtt_puts(call_names[st]); rtt_puts("\r\n");
  ev_post(EV_CALL, 0, (uint16_t)st);
}

static void call_end_reason(end_reason_t why)    /* BUSY / NO ANSWER can arrive just after the disconnect report */
{
  if (mi.call == CALL_ENDED) {
    if ((sys_ms() - mi.call_ended_ms) < 3000u && mi.end_reason != why) { mi.end_reason = why; ev_post(EV_CALL, 0, CALL_ENDED); }
  } else call_set(CALL_ENDED, why);
}

/* "+CLCC: 1,0,3,0,0,"5551234",129" */
static void parse_clcc(char *p)
{
  char *f[8];
  int n = split(p, f, 8);
  if (n < 4) return;
  int dir = to_int(f[1]), stat = to_int(f[2]), mode = to_int(f[3]);
  if (mode != 0) return;                         /* not a voice call */
  if (n >= 6) { char num[32]; unquote(num, f[5], sizeof(num)); if (num[0]) strcpy(mi.number, num); }
  switch (stat) {
    case 0: call_set(CALL_ACTIVE, END_NORMAL); break;
    case 2: mi.outgoing = true;  call_set(CALL_DIALING, END_NORMAL); break;
    case 3: mi.outgoing = true;  call_set(CALL_ALERTING, END_NORMAL); break;
    case 4: if (dir == 1) { mi.outgoing = false; call_set(CALL_INCOMING, END_NORMAL); } break;
    case 6: call_set(CALL_ENDED, END_NORMAL); break;
    default: break;
  }
}

/* ---------------- network status ---------------- */
static bool status_changed;

static void set_u8(uint8_t *dst, uint8_t v) { if (*dst != v) { *dst = v; status_changed = true; } }

static void set_sim(sim_state_t s)
{
  if (mi.sim == s) return;
  mi.sim = s; status_changed = true;
  rtt_puts(s == SIM_READY ? "[modem] SIM ready\r\n" : s == SIM_ABSENT ? "[modem] no SIM\r\n" : s == SIM_LOCKED ? "[modem] SIM needs a PIN\r\n" : "[modem] SIM error\r\n");
  if (s != SIM_READY) { mi.op[0] = 0; mi.creg = mi.cereg = 0; }
}

static void update_registration(void)
{
  bool reg = (mi.creg == 1 || mi.creg == 5 || mi.cereg == 1 || mi.cereg == 5);
  bool lte = (mi.cereg == 1 || mi.cereg == 5);
  if (reg != mi.registered || lte != mi.lte) {
    mi.registered = reg; mi.lte = lte; status_changed = true;
    lp5030_set_out(NET_LED_OUT, reg ? NET_LED_LEVEL : 0u);
    rtt_puts(reg ? "[modem] registered on the network\r\n" : "[modem] not registered\r\n");
  }
}

static uint8_t reg_stat(char *p)                 /* "+CREG: 0,1" (read) or "+CREG: 1" (unsolicited) */
{
  char *f[6];
  int n = split(p, f, 6);
  int v = (n >= 2) ? to_int(f[1]) : to_int(f[0]);
  return (uint8_t)((v < 0) ? 0 : v);
}

/* ---------------- SMS ---------------- */
static sms_t    sms_box[SMS_MAX];          /* filled oldest -> newest while listing, sorted newest first at the end */
static uint8_t  sms_n;
static sms_t   *sms_cur;                   /* entry whose text lines are being collected, or NULL */
static uint8_t  sms_cur_dcs;
static uint8_t  sms_unread_bits[32];       /* unread flags by storage index (0..255), kept across list refreshes */
static bool     sms_loaded, sms_ready, sms_setup_done, sms_refresh_queued, sms_new_pending;
static bool     sms_sending, sms_body_sent;
static char     sms_out[SMS_TEXT_MAX + 1];
static uint32_t sms_ready_t0;

static bool unread_get(uint8_t i) { return (sms_unread_bits[i >> 3] >> (i & 7)) & 1u; }
static void unread_set(uint8_t i, bool v)
{
  if (v) sms_unread_bits[i >> 3] |= (uint8_t)(1u << (i & 7));
  else   sms_unread_bits[i >> 3] &= (uint8_t)~(1u << (i & 7));
}

uint8_t      modem_sms_count(void)  { return sms_n; }
const sms_t *modem_sms(uint8_t i)   { return (i < sms_n) ? &sms_box[i] : 0; }
bool         modem_sms_loaded(void) { return sms_loaded; }
bool         modem_sms_busy(void)   { return sms_sending; }
uint8_t      modem_sms_unread(void)
{
  uint8_t n = 0;
  for (uint8_t i = 0; i < sms_n; i++) if (sms_box[i].unread) n++;
  return n;
}

void modem_sms_refresh(void)
{
  if (sms_refresh_queued || !mi.alive) return;
  if (q_push("AT+CMGL=\"ALL\"", F_SMSLST, false)) sms_refresh_queued = true;
}

void modem_sms_mark_read(uint8_t i)
{
  if (i >= sms_n || !sms_box[i].unread) return;
  sms_box[i].unread = false;
  unread_set(sms_box[i].idx, false);
  ev_post(EV_SMS, 0, SMS_EV_LIST);
}

void modem_sms_delete(uint8_t i)
{
  if (i >= sms_n) return;
  char b[20] = "AT+CMGD=";
  str_cat_u(b, sms_box[i].idx);
  unread_set(sms_box[i].idx, false);
  q_push(b, 0, false);
  for (uint8_t k = i; k + 1u < sms_n; k++) sms_box[k] = sms_box[k + 1u];   /* gone from the screen at once */
  sms_n--;
  ev_post(EV_SMS, 0, SMS_EV_LIST);
  modem_sms_refresh();
}

bool modem_sms_send(const char *number, const char *text)
{
  if (sms_sending || !number[0] || !text[0]) return false;
  unsigned n = 0;
  for (const char *p = text; *p && n < SMS_TEXT_MAX; p++)
    if (*p != 0x1A && *p != 0x1B) sms_out[n++] = *p;   /* Ctrl-Z / ESC would end or cancel the message */
  sms_out[n] = 0;
  char b[48] = "AT+CMGS=\"";
  str_cat(b, number);
  str_cat(b, "\"");
  if (!q_push(b, F_SMSSND, false)) return false;
  sms_sending = true;
  sms_body_sent = false;
  return true;
}

static void sms_send_done(bool ok)
{
  sms_sending = false;
  rtt_puts(ok ? "[sms] sent\r\n" : "[sms] sending failed\r\n");
  ev_post(EV_SMS, 0, ok ? SMS_EV_SENT : SMS_EV_FAILED);
}

/* called for every received character while AT+CMGS waits for "> " */
static bool sms_prompt(const char *line, uint8_t len)
{
  if (!busy || !(cur.flags & F_SMSSND) || sms_body_sent || len != 2 || line[0] != '>' || line[1] != ' ') return false;
  uart_modem_puts(sms_out);
  uart_modem_putc(0x1A);                           /* Ctrl-Z: send */
  sms_body_sent = true;
  rtt_puts("> "); rtt_puts(sms_out); rtt_puts(" <Ctrl-Z>\r\n");
  return true;
}

/* UCS2 hex ("00480069 2019...") -> ASCII, in place */
static void ucs2_to_ascii(char *s)
{
  size_t n = strlen(s);
  if (n < 4 || (n % 4u) != 0u) return;
  for (size_t i = 0; i < n; i++) {
    char c = s[i];
    if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f'))) return;   /* not hex after all */
  }
  char *w = s;
  for (size_t i = 0; i < n; i += 4) {
    uint16_t u = 0;
    for (int k = 0; k < 4; k++) {
      char c = s[i + k];
      u = (uint16_t)((u << 4) | (uint16_t)((c <= '9') ? c - '0' : (c | 0x20) - 'a' + 10));
    }
    char a;
    if (u >= 0x20u && u < 0x7Fu) a = (char)u;
    else if (u == 0x0Au || u == 0x0Du) a = ' ';
    else if (u == 0x2018u || u == 0x2019u) a = '\'';
    else if (u == 0x201Cu || u == 0x201Du) a = '"';
    else if (u == 0x2013u || u == 0x2014u) a = '-';
    else if (u == 0x2026u) { if (w + 3 <= s + i + 4) { *w++ = '.'; *w++ = '.'; } a = '.'; }
    else if (u >= 0xDC00u && u <= 0xDFFFu) continue;   /* second half of an emoji */
    else a = '?';
    *w++ = a;
  }
  *w = 0;
}

static void sms_finish_entry(void)
{
  if (sms_cur && (sms_cur_dcs & 0x0Cu) == 0x08u) ucs2_to_ascii(sms_cur->text);
  sms_cur = 0;
}

static void sms_list_begin(void)
{
  sms_n = 0;
  sms_cur = 0;
}

static void sms_list_end(bool ok)
{
  sms_finish_entry();
  sms_refresh_queued = false;
  if (!ok) { rtt_puts("[sms] could not read the message list\r\n"); return; }
  /* newest first: network timestamps "yy/MM/dd,hh:mm:ss" sort as text */
  for (uint8_t i = 1; i < sms_n; i++) {
    sms_t t = sms_box[i];
    int8_t j = (int8_t)(i - 1);
    while (j >= 0 && strcmp(sms_box[j].time, t.time) < 0) { sms_box[j + 1] = sms_box[j]; j--; }
    sms_box[j + 1] = t;
  }
  bool first = !sms_loaded;
  sms_loaded = true;
  rtt_puts("[sms] "); char b[8]; u32_to_str(b, sms_n); rtt_puts(b); rtt_puts(" messages, ");
  u32_to_str(b, modem_sms_unread()); rtt_puts(b); rtt_puts(" unread\r\n");
  ev_post(EV_SMS, 0, SMS_EV_LIST);
  if (sms_new_pending && !first) ev_post(EV_SMS, 0, SMS_EV_NEW);
  sms_new_pending = false;
}

/* "+CMGL: 3,"REC UNREAD","+13035551234","","26/12/08,20:30:15-28",145,4,0,0,"+1206...",145,5" */
static void sms_header(char *p)
{
  sms_finish_entry();
  char *f[13];
  int n = split(p, f, 13);
  if (n < 5) return;
  char stat[16];
  unquote(stat, f[1], sizeof(stat));
  if (!starts(stat, "REC")) return;                /* sent / unsent drafts are not shown */
  if (sms_n == SMS_MAX) { for (uint8_t k = 0; k + 1u < SMS_MAX; k++) sms_box[k] = sms_box[k + 1u]; sms_n--; }
  sms_t *m = &sms_box[sms_n++];
  memset(m, 0, sizeof(*m));
  int idx = to_int(f[0]);
  m->idx = (uint8_t)((idx < 0) ? 0 : idx);
  if (starts(stat, "REC UNREAD")) unread_set(m->idx, true);
  m->unread = unread_get(m->idx);
  unquote(m->from, f[2], sizeof(m->from));
  unquote(m->time, f[4], sizeof(m->time));
  sms_cur_dcs = (n >= 9) ? (uint8_t)to_int(f[8]) : 0u;
  sms_cur = m;
}

/* a text line after a +CMGL header */
static bool sms_body_line(const char *l)
{
  if (!sms_cur || starts(l, "+CMGL: ")) return false;
  size_t have = strlen(sms_cur->text);
  if (have && have < SMS_TEXT_MAX) sms_cur->text[have++] = ' ';    /* a line break inside the message */
  size_t i = 0;
  while (l[i] && have < SMS_TEXT_MAX) sms_cur->text[have++] = l[i++];
  sms_cur->text[have] = 0;
  return true;
}

/* "+CMTI: "ME",5" : a new message was stored */
static void sms_cmti(char *p)
{
  char *f[3];
  int n = split(p, f, 3);
  if (n >= 2) { int i = to_int(f[1]); if (i >= 0 && i < 256) unread_set((uint8_t)i, true); }
  rtt_puts("[sms] new message\r\n");
  sms_new_pending = true;
  modem_sms_refresh();
}

/* SMS commands work only once the SIM is ready and the modem has said "SMS DONE" (or ~15 s later) */
static void sms_step(uint32_t now)
{
  if (!mi.alive || mi.sim != SIM_READY) { sms_setup_done = false; sms_ready_t0 = now; return; }
  if (!sms_ready && (now - sms_ready_t0) >= 15000u) sms_ready = true;
  if (!sms_ready || sms_setup_done || !q_empty() || busy) return;
  sms_setup_done = true;
  q_push("AT+CMGF=1", 0, false);                 /* text mode */
  q_push("AT+CSCS=\"IRA\"", 0, false);           /* plain ASCII */
  q_push("AT+CSDH=1", 0, false);                 /* list shows the coding (to spot UCS2) */
  q_push("AT+CNMI=2,1,0,0,0", 0, false);         /* new message -> "+CMTI: <mem>,<index>" */
  modem_sms_refresh();
}

/* ---------------- one received line ---------------- */
static bool is_urc(const char *l)
{
  static const char *const urc[] = { "RING", "+CLIP", "+CLCC", "VOICE CALL", "NO CARRIER", "BUSY", "NO ANSWER",
                                     "MISSED_CALL", "RDY", "+CPIN: NOT", "+SIMCARD", "+CMTI", "PB DONE", "SMS DONE" };
  for (unsigned i = 0; i < sizeof(urc) / sizeof(urc[0]); i++) if (starts(l, urc[i])) return true;
  return false;
}

static uint8_t s_poll_fail;

static void final_result(bool ok, const char *line)
{
  busy = false;
  if (cur.flags & F_SMSLST) sms_list_end(ok);
  if (cur.flags & F_SMSSND) sms_send_done(ok);
  /* watchdog: three status queries in a row with no reply at all = the modem is gone */
  if (strcmp(line, "timeout") != 0) s_poll_fail = 0;
  else if ((cur.flags & F_QUIET) && ++s_poll_fail >= 3 && !mi.lost) {
    mi.lost = true; mi.alive = false; mi.ready = false;
    rtt_puts("[modem] stopped answering - probing with AT again\r\n");
    ev_post(EV_MODEM, 0, 0);
  }
  if (cur.flags & F_PROBE) {
    if (ok && !mi.alive) {
      mi.alive = true;
      if (mi.lost) { mi.lost = false; rtt_puts("[modem] answering again\r\n"); ev_post(EV_MODEM, 0, 0); }
      rtt_puts("[modem] answered AT - sending start-up commands\r\n");
      q_push("ATE0", 0, false);                  /* no echo: replies are easier to parse */
      q_push("AT+CMEE=2", 0, false);             /* errors as text, e.g. "+CME ERROR: SIM not inserted" */
      q_push("AT+CLIP=1", 0, false);             /* caller ID with RING */
      q_push("AT+CLCC=1", 0, false);             /* report every call state change (+CLCC: ...) */
      q_push("AT+CVHU=0", 0, false);             /* ATH really hangs up */
      q_push("AT+CTZU=1", 0, false);             /* take time and time zone from the network */
      q_push("AT+COPS=3,0", 0, false);           /* operator name as long text */
      q_push("AT+CSDVC=1", 0, false);            /* voice on the handset path by default */
#if MIC_SEL_ENABLE
      { char b[32] = "AT+CGDRT="; str_cat_u(b, MIC_SEL_GPIO_ID); str_cat(b, ",1"); q_push(b, 0, false); }
      { char b[32] = "AT+CGSETV="; str_cat_u(b, MIC_SEL_GPIO_ID); str_cat(b, ",0"); q_push(b, 0, false); }
#endif
      { char b[16] = "AT+CLVL="; str_cat_u(b, mi.volume); q_push(b, 0, false); }
    }
    return;
  }
  if ((cur.flags & F_DIAL) && !ok) call_set(CALL_ENDED, (mi.sim == SIM_ABSENT) ? END_NO_SIM : END_FAILED);
  if (cur.flags & F_HANGUP) {
    if (mi.call != CALL_IDLE && mi.call != CALL_ENDED) call_set(CALL_ENDED, END_NORMAL);
  }
  if (!ok && log_this(cur.flags)) { rtt_puts("[modem] '"); rtt_puts(cur.cmd); rtt_puts("' failed: "); rtt_puts(line); rtt_puts("\r\n"); }
}

static void parse_line(char *l)
{
  bool quiet = busy && (cur.flags & F_QUIET) && !MODEM_LOG_POLLS;
  if (!quiet || is_urc(l)) { rtt_puts(l); rtt_puts("\r\n"); }

  /* final results of the command in flight */
  if (busy) {
    if (strcmp(l, "OK") == 0) { final_result(true, l); return; }
    if (strcmp(l, "ERROR") == 0 || starts(l, "+CME ERROR") || starts(l, "+CMS ERROR")) {
      if (strstr(l, "SIM not inserted") || strcmp(l, "+CME ERROR: 10") == 0) set_sim(SIM_ABSENT);
      final_result(false, l);
      return;
    }
  } else if (starts(l, "+CME ERROR")) {
    if (strstr(l, "SIM not inserted")) set_sim(SIM_ABSENT);     /* printed by itself at boot */
  }
  if (sms_body_line(l)) return;

  if (strcmp(l, "RDY") == 0) { rtt_puts("[modem] booted (RDY)\r\n"); }
  else if (strcmp(l, "SMS DONE") == 0) sms_ready = true;
  else if (starts(l, "+CMGL: ")) sms_header(l + 7);
  else if (starts(l, "+CMTI: ")) sms_cmti(l + 7);
  else if (starts(l, "+CPIN: ")) {
    const char *v = l + 7;
    if (starts(v, "READY")) set_sim(SIM_READY);
    else if (starts(v, "SIM PIN") || starts(v, "SIM PUK")) set_sim(SIM_LOCKED);
    else if (starts(v, "NOT INSERTED")) set_sim(SIM_ABSENT);
  }
  else if (starts(l, "+SIMCARD: NOT AVAILABLE")) set_sim(SIM_ABSENT);
  else if (starts(l, "+CSQ: ")) {
    int r = to_int(l + 6);
    if (r < 0) r = 99;
    uint8_t bars = (r == 99 || r < 2) ? 0u : (r < 10) ? 1u : (r < 15) ? 2u : (r < 20) ? 3u : 4u;
    set_u8(&mi.rssi, (uint8_t)r);
    set_u8(&mi.bars, bars);
  }
  else if (starts(l, "+CREG: "))  { set_u8(&mi.creg,  reg_stat(l + 7));  update_registration(); }
  else if (starts(l, "+CEREG: ")) { set_u8(&mi.cereg, reg_stat(l + 8)); update_registration(); }
  else if (starts(l, "+COPS: ")) {
    char *f[5];
    int n = split(l + 7, f, 5);
    char op[sizeof(mi.op)] = "";
    if (n >= 3) unquote(op, f[2], sizeof(op));
    if (strcmp(op, mi.op) != 0) { strcpy(mi.op, op); status_changed = true; }
  }
  else if (starts(l, "+CCLK: ")) parse_cclk(l + 7);
  else if (starts(l, "+CLCC: ")) parse_clcc(l + 7);
  else if (starts(l, "VOICE CALL: BEGIN")) call_set(CALL_ACTIVE, END_NORMAL);
  else if (starts(l, "VOICE CALL: END"))   call_set(CALL_ENDED, END_NORMAL);
  else if (strcmp(l, "NO CARRIER") == 0)   call_end_reason(END_NORMAL);
  else if (strcmp(l, "BUSY") == 0)         call_end_reason(END_BUSY);
  else if (strcmp(l, "NO ANSWER") == 0)    call_end_reason(END_NO_ANSWER);
  else if (starts(l, "MISSED_CALL"))       call_set(CALL_ENDED, END_NORMAL);
  else if (strcmp(l, "RING") == 0) {
    if (mi.call == CALL_IDLE) { mi.outgoing = false; mi.number[0] = 0; call_set(CALL_INCOMING, END_NORMAL); }
  }
  else if (starts(l, "+CLIP: ")) {
    char *f[3];
    split(l + 7, f, 3);
    unquote(mi.number, f[0], sizeof(mi.number));
    if (mi.call == CALL_IDLE) { mi.outgoing = false; call_set(CALL_INCOMING, END_NORMAL); }
    else ev_post(EV_CALL, 0, (uint16_t)mi.call);
  }
}

/* ---------------- power-up ---------------- */
typedef enum { PW_OFF, PW_WAIT_PG, PW_SETTLE, PW_KEY, PW_BOOT, PW_PROBE, PW_RUN } pw_t;
static pw_t     pw = PW_OFF;
static uint32_t pw_t0;
static bool     rdy_seen;

void modem_init(void)
{
  memset(&mi, 0, sizeof(mi));
  mi.rssi = 99;
  mi.volume = settings()->volume;
  GPIO_PinModeSet(gpioPortA, 6, gpioModePushPull, 0);  /* PWRKEY idle    */
  GPIO_PinModeSet(gpioPortA, 7, gpioModePushPull, 0);  /* RESET released */
  GPIO_PinModeSet(gpioPortD, 1, gpioModeInput, 0);     /* PG             */
  GPIO_PinModeSet(gpioPortD, 0, gpioModePushPull, 1);  /* 3.8 V rail ON  */
  pw_t0 = sys_ms();
  pw = PW_WAIT_PG;
}

const modem_info_t *modem_info(void) { return &mi; }

static void power_step(uint32_t now)
{
  switch (pw) {
    case PW_WAIT_PG:
      if (GPIO_PinInGet(gpioPortD, 1) || (now - pw_t0) >= PG_TIMEOUT_MS) { pw_t0 = now; pw = PW_SETTLE; }
      break;
    case PW_SETTLE:
      if ((now - pw_t0) >= VBAT_SETTLE_MS) { GPIO_PinOutSet(gpioPortA, 6); pw_t0 = now; pw = PW_KEY; }
      break;
    case PW_KEY:
      if ((now - pw_t0) >= PWRKEY_PULSE_MS) {
        GPIO_PinOutClear(gpioPortA, 6);
        mi.powered = true;
        pw_t0 = now; pw = PW_BOOT;
        rtt_puts("[modem] powered, waiting for it to boot...\r\n");
      }
      break;
    case PW_BOOT:
      if (rdy_seen || (now - pw_t0) >= MODEM_BOOT_WAIT_MS) { pw_t0 = now - PROBE_PERIOD_MS; pw = PW_PROBE; }
      break;
    case PW_PROBE:
      if (mi.alive) { pw = PW_RUN; break; }
      if (!busy && q_empty() && (now - pw_t0) >= PROBE_PERIOD_MS) { pw_t0 = now; q_push("AT", F_PROBE, false); }
      break;
    default:
      break;
  }
}

/* ---------------- periodic status polling ---------------- */
static const char *const polls[] = { "AT+CPIN?", "AT+CSQ", "AT+CREG?", "AT+CEREG?", "AT+COPS?", "AT+CCLK?" };
static uint8_t  poll_idx;
static uint32_t poll_t0;

static void poll_step(uint32_t now)
{
  if (pw != PW_RUN || busy || !q_empty()) return;
  if (!mi.ready) { mi.ready = true; status_changed = true; rtt_puts("[modem] ready\r\n"); }
  if ((now - poll_t0) < MODEM_POLL_MS) return;
  poll_t0 = now;
  const char *c = polls[poll_idx];
  poll_idx = (uint8_t)((poll_idx + 1u) % (sizeof(polls) / sizeof(polls[0])));
  if (mi.sim == SIM_ABSENT && (c == polls[2] || c == polls[3] || c == polls[4])) return;   /* nothing to ask without a SIM */
  q_push(c, F_QUIET, false);
}

/* ---------------- RTT terminal -> modem ---------------- */
static void rtt_input_step(void)
{
  static char buf[64];
  static uint8_t n;
  uint8_t c;
  while (rtt_getc(&c)) {
    if (c == '\r' || c == '\n') {
      if (n) { buf[n] = 0; modem_raw(buf); n = 0; }
    } else if (n < sizeof(buf) - 1u) buf[n++] = (char)c;
  }
}

void modem_task(void)
{
  uint32_t now = sys_ms();
  power_step(now);

  /* received characters -> lines */
  static char line[200];
  static uint8_t ll;
  uint8_t c;
  if (pw >= PW_BOOT) {
    while (uart_modem_getc(&c)) {
      if (c == '\n') {
        line[ll] = 0;
        if (ll) {
          if (strcmp(line, "RDY") == 0) rdy_seen = true;
          status_changed = false;
          parse_line(line);
          if (status_changed) ev_post(EV_MODEM, 0, 0);
        }
        ll = 0;
      } else if (c != '\r' && ll < sizeof(line) - 1u) {
        line[ll++] = (char)c;
        if (sms_prompt(line, ll)) ll = 0;
      }
    }
  } else {
    while (uart_modem_getc(&c)) { }              /* line noise while the module powers up */
  }

  /* command timeout */
  if (busy) {
    uint32_t to = (cur.flags & F_DIAL) ? DIAL_TIMEOUT_MS
                : (cur.flags & F_PROBE) ? PROBE_PERIOD_MS
                : (cur.flags & F_SMSSND) ? 60000u                       /* SMS send: up to a minute */
                : (cur.flags & F_SMSLST) ? 20000u
                : (strncmp(cur.cmd, "AT+COPS=?", 9) == 0) ? 180000u     /* network scan: up to ~3 min */
                : CMD_TIMEOUT_MS;
    if ((now - cur_t0) >= to) {
      if (!(cur.flags & F_PROBE) && log_this(cur.flags)) { rtt_puts("[modem] no reply to "); rtt_puts(cur.cmd); rtt_puts("\r\n"); }
      final_result(false, "timeout");
    }
  }

  if (mi.lost && pw == PW_RUN) { pw = PW_PROBE; pw_t0 = now - PROBE_PERIOD_MS; }
  status_changed = false;
  sms_step(now);
  poll_step(now);
  if (status_changed) ev_post(EV_MODEM, 0, 0);
  rtt_input_step();
  q_send_next();
}

/* ---------------- call control ---------------- */
bool modem_dial(const char *number, bool speaker)
{
  if (mi.call != CALL_IDLE || !number[0]) return false;
  strncpy(mi.number, number, sizeof(mi.number) - 1u);
  mi.number[sizeof(mi.number) - 1u] = 0;
  mi.outgoing = true;
  mi.muted = false;
  modem_set_speaker(speaker);
  char b[48] = "ATD";
  str_cat(b, mi.number);
  str_cat(b, ";");
  q_push(b, F_DIAL, false);
  call_set(CALL_DIALING, END_NORMAL);
  return true;
}

void modem_hangup(void)
{
  for (uint8_t i = q_head; i != q_tail; i = (uint8_t)((i + 1u) % Q_LEN))   /* a queued ATD that was not sent yet */
    if (q[i].flags & F_DIAL) q[i].cmd[0] = 0;
  if (mi.call == CALL_DIALING && !(busy && (cur.flags & F_DIAL)) && !mi.alive) { call_set(CALL_ENDED, END_NORMAL); return; }
  q_push("AT+CHUP", F_HANGUP, true);
}

void modem_answer(bool speaker)
{
  if (mi.call != CALL_INCOMING) return;
  mi.muted = false;
  modem_set_speaker(speaker);
  q_push("ATA", 0, false);
}

void modem_call_clear(void)
{
  if (mi.call == CALL_ENDED) { mi.call = CALL_IDLE; mi.number[0] = 0; ev_post(EV_CALL, 0, CALL_IDLE); }
}

void modem_set_speaker(bool on)
{
  mi.speaker = on;
  q_push(on ? "AT+CSDVC=3" : "AT+CSDVC=1", 0, false);
#if MIC_SEL_ENABLE
  char b[32] = "AT+CGSETV=";
  str_cat_u(b, MIC_SEL_GPIO_ID);
  str_cat(b, on ? ",1" : ",0");                  /* high = base-unit mic, low = handset mic */
  q_push(b, 0, false);
#endif
}

void modem_set_mute(bool on)
{
  mi.muted = on;
  q_push(on ? "AT+CMUT=1" : "AT+CMUT=0", 0, false);
}

void modem_set_volume(uint8_t level)
{
  if (level > 5u) level = 5u;
  mi.volume = level;
  if (!mi.alive) return;                         /* not up yet: the start-up commands send mi.volume */
  char b[16] = "AT+CLVL=";
  str_cat_u(b, level);
  q_push(b, 0, false);
}

void modem_dtmf(char c)
{
  char b[16] = "AT+VTS=";
  size_t n = strlen(b);
  b[n] = c; b[n + 1] = 0;
  q_push(b, 0, false);
}

void modem_raw(const char *cmd) { q_push(cmd, 0, false); }
