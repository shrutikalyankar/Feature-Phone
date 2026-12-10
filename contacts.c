#include <string.h>
#include "contacts.h"
#include "userfs.h"

static contact_t list[CONTACTS_MAX];
static uint16_t  n_list;

static char lower(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c; }

static int cmp_name(const char *a, const char *b)
{
  while (*a && lower(*a) == lower(*b)) { a++; b++; }
  return (int)(unsigned char)lower(*a) - (int)(unsigned char)lower(*b);
}

/* copies one CSV field starting at *p (stops at ',' or end of line), returns it trimmed and cleaned in dst */
static const char *field(const char *p, const char *end, char *dst, uint32_t max, bool *at_eol)
{
  uint32_t n = 0;
  bool quoted = false;
  while (p < end && (*p == ' ' || *p == '\t')) p++;
  if (p < end && *p == '"') { quoted = true; p++; }
  while (p < end) {
    char c = *p;
    if (quoted) {
      if (c == '"') { if (p + 1 < end && p[1] == '"') { p++; } else { quoted = false; p++; continue; } }
    } else if (c == ',' || c == '\t' || c == ';' || c == '\n' || c == '\r') break;
    if (n < max) dst[n++] = ((unsigned char)c >= 32u && (unsigned char)c < 127u) ? c : '?';
    p++;
  }
  while (n && dst[n - 1u] == ' ') n--;
  dst[n] = 0;
  *at_eol = (p >= end || *p == '\n' || *p == '\r');
  if (p < end && (*p == ',' || *p == '\t' || *p == ';')) p++;
  return p;
}

/* a usable phone number: digits and + - ( ) . space # *, at least one digit. "9.20E+11" (Excel's scientific notation) is rejected. */
static bool number_ok(const char *s)
{
  bool digit = false;
  for (; *s; s++) {
    char c = *s;
    if (c >= '0' && c <= '9') digit = true;
    else if (!(c == '+' || c == '-' || c == '(' || c == ')' || c == '.' || c == ' ' || c == '#' || c == '*')) return false;
  }
  return digit;
}

uint16_t contacts_parse(const char *t, uint32_t len)
{
  const char *p = t, *end = t + len;
  n_list = 0;
  if (len >= 3u && (unsigned char)p[0] == 0xEF && (unsigned char)p[1] == 0xBB && (unsigned char)p[2] == 0xBF) p += 3;
  while (p < end && n_list < CONTACTS_MAX) {
    while (p < end && (*p == '\n' || *p == '\r')) p++;
    if (p >= end) break;
    contact_t c;
    bool eol;
    p = field(p, end, c.name, CONTACT_NAME_MAX, &eol);
    c.number[0] = 0;
    if (!eol) p = field(p, end, c.number, CONTACT_NUM_MAX, &eol);
    while (p < end && *p != '\n' && *p != '\r') p++;       /* ignore any further columns */
    if (!c.name[0] || !number_ok(c.number)) continue;       /* header, blank or incomplete line */
    uint16_t i = n_list++;                                  /* insertion sort */
    while (i > 0 && cmp_name(list[i - 1u].name, c.name) > 0) { list[i] = list[i - 1u]; i--; }
    list[i] = c;
  }
  return n_list;
}

bool contacts_load(void)
{
  static char buf[CONTACTS_FILE_MAX];
  ufs_entry_t e;
  n_list = 0;
  if (!userfs_mounted() || !userfs_find(CONTACTS_FILE, &e)) return false;
  uint32_t n = e.size > CONTACTS_FILE_MAX ? CONTACTS_FILE_MAX : e.size;
  if (!userfs_read(&e, 0, (uint8_t *)buf, n)) return false;
  contacts_parse(buf, n);
  return true;
}

uint16_t         contacts_count(void) { return n_list; }
const contact_t *contacts_get(uint16_t i) { return i < n_list ? &list[i] : 0; }

/* compare by digits only, last 10 digits (so +1 720 555 0101 = 7205550101 = (720) 555-0101); shorter numbers must match whole */
static uint32_t digits_of(const char *s, char *d)
{
  uint32_t n = 0;
  for (; *s; s++) if (*s >= '0' && *s <= '9' && n < 31u) d[n++] = *s;
  d[n] = 0;
  return n;
}

const char *contacts_name_for(const char *number)
{
  char a[32], b[32];
  uint32_t na = digits_of(number, a);
  if (na < 3u) return 0;
  for (uint16_t i = 0; i < n_list; i++) {
    uint32_t nb = digits_of(list[i].number, b);
    if (na >= 7u && nb >= 7u) {                          /* long numbers: compare the last 10 digits */
      uint32_t n = (na < nb) ? na : nb;
      if (n > 10u) n = 10u;
      if (memcmp(a + na - n, b + nb - n, n) == 0) return list[i].name;
    } else if (na == nb && memcmp(a, b, na) == 0) {      /* short numbers (911, extensions): whole number */
      return list[i].name;
    }
  }
  return 0;
}
