#include <string.h>
#include "xfer.h"
#include "userfs.h"
#include "fpak.h"

typedef enum { X_IDLE, X_RECV } xstate_t;

static xstate_t s_state;
static char     s_name[USERFS_NAME_MAX + 1u];
static uint32_t s_size, s_crc_exp, s_crc;
static uint32_t s_got;                    /* bytes received from the PC */
static uint32_t s_written;                /* bytes already on the card */
static uint32_t s_sector;                 /* next sector index in the file */
static uint16_t s_fill;
static bool     s_pending;                /* a full block waits for xfer_task */
static uint8_t  s_buf[XFER_BLOCK];
static uint32_t s_t_last;
static uint8_t  s_err;
static uint32_t s_done;

static uint32_t get32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static void put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }

static void reply2(uint8_t cmd, uint8_t code)
{
  uint8_t r[2] = { cmd, code };
  xfer_notify(r, 2);
}

void xfer_init(void)
{
  s_state = X_IDLE; s_pending = false; s_fill = 0; s_err = 0; s_done = 0;
  (void)userfs_mount();
}

bool        xfer_active(void)         { return s_state == X_RECV; }
const char *xfer_name(void)           { return s_name; }
uint8_t     xfer_last_error(void)     { return s_err; }
uint32_t    xfer_files_received(void) { return s_done; }
static uint32_t s_changes;
uint32_t    xfer_changes(void)        { return s_changes; }
uint8_t     xfer_percent(void)        { return s_size ? (uint8_t)(((uint64_t)s_written * 100u) / s_size) : 0u; }

static void fail(uint8_t cmd, uint8_t code)       /* ends the transfer, nothing is stored */
{
  userfs_cancel();
  s_state = X_IDLE; s_pending = false; s_fill = 0;
  s_err = code;
  reply2(cmd, code);
}

void xfer_on_disconnect(void)
{
  if (s_state == X_RECV) { userfs_cancel(); s_err = XE_TIMEOUT; }
  s_state = X_IDLE; s_pending = false; s_fill = 0;
}

static uint8_t map_ufs(int e)
{
  switch (e) {
    case UFS_ERR_NOT_MOUNTED: return XE_NO_FS;
    case UFS_ERR_BAD_NAME:    return XE_BAD_NAME;
    case UFS_ERR_NO_SPACE:    return XE_NO_SPACE;
    case UFS_ERR_TOO_MANY:    return XE_TOO_MANY;
    case UFS_ERR_NOT_FOUND:   return XE_NOT_FOUND;
    default:                  return XE_WRITE;
  }
}

static void cmd_put(const uint8_t *d, uint16_t n)
{
  if (s_state != X_IDLE) { reply2(0x01, XE_BUSY); return; }
  if (n < 10u || n > 9u + USERFS_NAME_MAX) { reply2(0x01, XE_BAD_NAME); return; }
  char name[USERFS_NAME_MAX + 1u];
  memcpy(name, d + 9, (size_t)n - 9u);
  name[n - 9u] = 0;
  uint32_t size = get32(d + 1), crc = get32(d + 5);
  int e = userfs_begin(name, size);
  if (e != UFS_OK) { s_err = map_ufs(e); reply2(0x01, s_err); return; }
  strcpy(s_name, name);
  s_size = size; s_crc_exp = crc; s_crc = 0;
  s_got = s_written = 0; s_sector = 0; s_fill = 0; s_pending = false; s_err = 0;
  s_t_last = xfer_now_ms();
  if (size == 0u) {                                         /* empty file: nothing to receive */
    bool ok = (crc == 0u) && userfs_commit(0u);
    if (!ok) { userfs_cancel(); s_err = (crc == 0u) ? XE_WRITE : XE_CRC; reply2(0x01, s_err); return; }
    s_done++; s_changes++;
    uint8_t r[4] = { 0x01, 0, (uint8_t)XFER_BLOCK, (uint8_t)(XFER_BLOCK >> 8) };
    xfer_notify(r, 4);
    uint8_t dn[11] = { 0x11, 0 }; put32(dn + 2, 0); put32(dn + 6, 0);
    xfer_notify(dn, 10);
    return;
  }
  s_state = X_RECV;
  uint8_t r[4] = { 0x01, 0, (uint8_t)XFER_BLOCK, (uint8_t)(XFER_BLOCK >> 8) };
  xfer_notify(r, 4);
}

static void cmd_list(void)
{
  uint16_t count = userfs_count();
  if (!count) { uint8_t r[4] = { 0x03, 0, 0, 0 }; xfer_notify(r, 4); return; }
  for (uint16_t i = 0; i < count; i++) {
    ufs_entry_t e;
    if (!userfs_get(i, &e)) break;
    uint8_t r[8 + USERFS_NAME_MAX];
    r[0] = 0x03; r[1] = 0; r[2] = (uint8_t)i; r[3] = (uint8_t)count;
    put32(r + 4, e.size);
    size_t l = strlen(e.name);
    memcpy(r + 8, e.name, l);
    xfer_notify(r, (uint8_t)(8u + l));
  }
}

static void cmd_info(void)
{
  uint8_t r[13];
  r[0] = 0x05; r[1] = 0; r[2] = (uint8_t)userfs_count();
  put32(r + 3, userfs_free_bytes() / 1024u);
  r[7] = (uint8_t)XFER_BLOCK; r[8] = (uint8_t)(XFER_BLOCK >> 8);
  r[9] = userfs_mounted() ? 1u : 0u;
  xfer_notify(r, 10);
}

void xfer_on_ctrl(const uint8_t *d, uint16_t n)
{
  if (n < 1u) return;
  s_t_last = xfer_now_ms();
  switch (d[0]) {
    case 0x01: cmd_put(d, n); break;
    case 0x03: if (s_state != X_IDLE) reply2(0x03, XE_BUSY); else cmd_list(); break;
    case 0x04: {
      if (s_state != X_IDLE) { reply2(0x04, XE_BUSY); break; }
      char name[USERFS_NAME_MAX + 1u];
      if (n < 2u || n > 1u + USERFS_NAME_MAX) { reply2(0x04, XE_BAD_NAME); break; }
      memcpy(name, d + 1, (size_t)n - 1u); name[n - 1u] = 0;
      int e = userfs_delete(name);
      if (e == UFS_OK) s_changes++;
      reply2(0x04, e == UFS_OK ? 0u : map_ufs(e));
      break;
    }
    case 0x05: cmd_info(); break;
    case 0x06:
      if (s_state == X_RECV) { userfs_cancel(); s_state = X_IDLE; s_pending = false; s_fill = 0; }
      reply2(0x06, 0);
      break;
    case 0x07:
      if (s_state != X_IDLE) { reply2(0x07, XE_BUSY); break; }
      if (n != 5u || memcmp(d + 1, "FMT!", 4) != 0) { reply2(0x07, XE_BAD_CMD); break; }
      { bool fok = userfs_format(); if (fok) s_changes++; reply2(0x07, fok ? 0u : XE_WRITE); }
      break;
    default: reply2(d[0], XE_BAD_CMD); break;
  }
}

void xfer_on_data(const uint8_t *d, uint16_t n)
{
  if (s_state != X_RECV) return;                            /* stray data after an error: ignore */
  s_t_last = xfer_now_ms();
  if (s_pending || s_got + n > s_size || (uint32_t)s_fill + n > XFER_BLOCK) { fail(0x10, XE_PROTOCOL); return; }
  memcpy(s_buf + s_fill, d, n);
  s_fill = (uint16_t)(s_fill + n);
  s_got += n;
  if (s_fill == XFER_BLOCK || s_got == s_size) s_pending = true;
}

void xfer_task(void)
{
  if (s_state != X_RECV) return;
  if (!s_pending) {
    if ((xfer_now_ms() - s_t_last) >= XFER_TIMEOUT_MS) fail(0x10, XE_TIMEOUT);
    return;
  }
  uint16_t len = s_fill;
  s_crc = fpak_crc32(s_crc, s_buf, len);
  uint32_t nsec = ((uint32_t)len + 511u) / 512u;
  for (uint32_t i = 0; i < nsec; i++) {
    uint8_t sec[512];
    uint32_t off = i * 512u, c = len - off;
    if (c > 512u) c = 512u;
    memcpy(sec, s_buf + off, c);
    if (c < 512u) memset(sec + c, 0, 512u - c);
    if (!userfs_write_sector(s_sector++, sec)) { fail(0x10, XE_WRITE); return; }
  }
  s_written += len;
  s_fill = 0;
  s_pending = false;
  s_t_last = xfer_now_ms();
  if (s_written < s_size) {
    uint8_t r[6] = { 0x10, 0 }; put32(r + 2, s_written);
    xfer_notify(r, 6);
    return;
  }
  if (s_crc != s_crc_exp) { fail(0x11, XE_CRC); return; }
  if (!userfs_commit(s_crc)) { fail(0x11, XE_WRITE); return; }
  s_state = X_IDLE;
  s_done++; s_changes++;
  uint8_t r[10] = { 0x11, 0 }; put32(r + 2, s_size); put32(r + 6, s_crc);
  xfer_notify(r, 10);
}
