#ifndef MODEM_H
#define MODEM_H
#include <stdbool.h>
#include <stdint.h>

/* SIM7600NA-H: power-on, a non-blocking AT command queue, a line parser for every reply and URC,
 * periodic status polling, and call control. Everything the UI shows comes from modem_info(). */

typedef enum { SIM_UNKNOWN = 0, SIM_READY, SIM_ABSENT, SIM_LOCKED, SIM_ERROR } sim_state_t;

typedef enum {
  CALL_IDLE = 0,
  CALL_DIALING,      /* ATD sent */
  CALL_ALERTING,     /* far end is ringing */
  CALL_ACTIVE,       /* connected */
  CALL_INCOMING,     /* RING */
  CALL_ENDED         /* finished: see end_reason; the UI calls modem_call_clear() when done showing it */
} call_state_t;

typedef enum { END_NORMAL = 0, END_BUSY, END_NO_ANSWER, END_FAILED, END_NO_SIM } end_reason_t;

typedef struct {
  /* modem */
  bool        powered;       /* PWRKEY sequence done */
  bool        alive;         /* answered "AT" */
  bool        ready;         /* start-up commands sent */
  bool        lost;          /* stopped answering (status queries time out) */
  /* network */
  sim_state_t sim;
  uint8_t     rssi;          /* AT+CSQ: 0..31, 99 = unknown */
  uint8_t     bars;          /* 0..4 */
  uint8_t     creg, cereg;   /* registration <stat>: 1 home, 5 roaming */
  bool        registered;
  bool        lte;
  char        op[24];        /* operator name, "" if none */
  /* clock (AT+CCLK, kept running between reads) */
  bool        time_valid;
  /* call */
  call_state_t call;
  end_reason_t end_reason;
  bool        outgoing;
  char        number[32];
  uint32_t    call_t0;       /* sys_ms() when the call connected */
  uint32_t    call_ended_ms; /* sys_ms() when it ended */
  bool        speaker;       /* true = speaker phone (CSDVC=3, base mic), false = handset */
  bool        muted;
  uint8_t     volume;        /* AT+CLVL 0..5 */
} modem_info_t;

typedef struct { uint16_t year; uint8_t month, day, hour, min, sec, wday; } phone_time_t;

void                modem_init(void);        /* powers the module up (non-blocking) */
void                modem_task(void);
const modem_info_t *modem_info(void);
bool                modem_clock(phone_time_t *t); /* current local time; false if the network has not set it yet */

/* call control (all non-blocking, results arrive as EV_CALL) */
bool modem_dial(const char *number, bool speaker);
void modem_hangup(void);
void modem_answer(bool speaker);
void modem_call_clear(void);                 /* CALL_ENDED -> CALL_IDLE */
void modem_set_speaker(bool on);
void modem_set_mute(bool on);
void modem_set_volume(uint8_t level);
void modem_dtmf(char c);

/* send any AT command (used for the RTT pass-through); the replies are printed to RTT */
void modem_raw(const char *cmd);

/* ---------------- SMS ----------------
 * Text mode, ASCII ("IRA") character set. Received messages are kept in a RAM inbox, newest first, refreshed from the
 * modem's storage at start-up, on every "+CMTI" (new message) and after a delete. UCS2 messages (phones send these
 * for emoji or curly quotes) are converted to ASCII, with '?' for anything that has no ASCII form. */
#define SMS_MAX       30
#define SMS_TEXT_MAX  160

typedef struct {
  uint8_t idx;                      /* storage index in the modem */
  bool    unread;
  char    from[24];
  char    time[24];                 /* "yy/MM/dd,hh:mm:ss+zz" as sent by the network */
  char    text[SMS_TEXT_MAX + 1];
} sms_t;

typedef enum { SMS_EV_LIST = 0, SMS_EV_NEW, SMS_EV_SENT, SMS_EV_FAILED } sms_event_t;

uint8_t      modem_sms_count(void);
const sms_t *modem_sms(uint8_t i);  /* 0 = newest */
uint8_t      modem_sms_unread(void);
bool         modem_sms_loaded(void);/* first list has arrived */
bool         modem_sms_busy(void);  /* a message is being sent */
void         modem_sms_refresh(void);
void         modem_sms_mark_read(uint8_t i);
void         modem_sms_delete(uint8_t i);
bool         modem_sms_send(const char *number, const char *text);   /* false if another send is in progress */

#endif
