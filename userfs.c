#include <string.h>
#include "userfs.h"
#include "sdspi.h"
#include "fpak.h"          /* fpak_crc32 */

#define ENT_SIZE   64u
#define CRC_OFF    508u

typedef struct { ufs_entry_t e; bool valid; } slot_t;

static slot_t   slot[USERFS_MAX_FILES];
static bool     s_mounted;
static uint32_t s_next_free;           /* first free data sector */
static uint32_t s_seq;
/* the upload in progress */
static bool     w_open;
static char     w_name[USERFS_NAME_MAX + 1u];
static uint32_t w_lba, w_size;

static void put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static uint32_t get32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

static uint32_t sectors_for(uint32_t bytes) { return (bytes + 511u) / 512u; }

/* ---- directory sector <-> slots ---- */
static bool write_dir_sector(uint32_t d)
{
  uint8_t b[512];
  memset(b, 0, sizeof(b));
  for (uint32_t i = 0; i < USERFS_PER_SECTOR; i++) {
    const slot_t *s = &slot[d * USERFS_PER_SECTOR + i];
    uint8_t *p = &b[i * ENT_SIZE];
    if (!s->valid) continue;
    memcpy(p, s->e.name, USERFS_NAME_MAX + 1u);
    put32(p + 32, s->e.lba); put32(p + 36, s->e.size); put32(p + 40, s->e.crc); put32(p + 44, s->e.seq);
    put32(p + 48, 1u);
  }
  put32(&b[CRC_OFF], fpak_crc32(0, b, CRC_OFF));
  return sd_write(USERFS_LBA + 1u + d, b) == SD_OK;
}

static void recompute(void)
{
  s_next_free = USERFS_DATA_LBA;
  s_seq = 0;
  for (unsigned i = 0; i < USERFS_MAX_FILES; i++) {
    if (!slot[i].valid) continue;
    uint32_t end = slot[i].e.lba + sectors_for(slot[i].e.size);
    if (end > s_next_free) s_next_free = end;
    if (slot[i].e.seq > s_seq) s_seq = slot[i].e.seq;
  }
}

/* a name can be present twice after a power cut between "new entry written" and "old entry removed": keep the newer */
static void dedupe(void)
{
  for (unsigned i = 0; i < USERFS_MAX_FILES; i++) {
    if (!slot[i].valid) continue;
    for (unsigned j = i + 1u; j < USERFS_MAX_FILES; j++) {
      if (!slot[j].valid || strcmp(slot[i].e.name, slot[j].e.name) != 0) continue;
      if (slot[i].e.seq >= slot[j].e.seq) slot[j].valid = false; else { slot[i].valid = false; break; }
    }
  }
}

bool userfs_mounted(void) { return s_mounted; }

bool userfs_mount(void)
{
  s_mounted = false;
  w_open = false;
  memset(slot, 0, sizeof(slot));
  uint8_t b[512];
  if (sd_read(USERFS_LBA, b) != SD_OK) return false;
  if (memcmp(b, "UFS1", 4) != 0 || get32(&b[8]) != fpak_crc32(0, b, 8)) return false;
  for (uint32_t d = 0; d < USERFS_DIR_SECTORS; d++) {
    if (sd_read(USERFS_LBA + 1u + d, b) != SD_OK) return false;
    if (get32(&b[CRC_OFF]) != fpak_crc32(0, b, CRC_OFF)) continue;       /* damaged sector: its files are lost, the rest still work */
    for (uint32_t i = 0; i < USERFS_PER_SECTOR; i++) {
      const uint8_t *p = &b[i * ENT_SIZE];
      if (get32(p + 48) != 1u) continue;
      slot_t *s = &slot[d * USERFS_PER_SECTOR + i];
      memcpy(s->e.name, p, USERFS_NAME_MAX + 1u);
      s->e.name[USERFS_NAME_MAX] = 0;
      s->e.lba = get32(p + 32); s->e.size = get32(p + 36); s->e.crc = get32(p + 40); s->e.seq = get32(p + 44);
      s->valid = userfs_name_ok(s->e.name) && s->e.lba >= USERFS_DATA_LBA;
    }
  }
  dedupe();
  recompute();
  s_mounted = true;
  return true;
}

bool userfs_format(void)
{
  uint8_t b[512];
  memset(slot, 0, sizeof(slot));
  w_open = false;
  memset(b, 0, sizeof(b));
  for (uint32_t d = 0; d < USERFS_DIR_SECTORS; d++) if (!write_dir_sector(d)) { s_mounted = false; return false; }
  memcpy(b, "UFS1", 4); put32(&b[4], 1u); put32(&b[8], fpak_crc32(0, b, 8));
  if (sd_write(USERFS_LBA, b) != SD_OK) { s_mounted = false; return false; }
  recompute();
  s_mounted = true;
  return true;
}

uint16_t userfs_count(void)
{
  uint16_t n = 0;
  for (unsigned i = 0; i < USERFS_MAX_FILES; i++) if (slot[i].valid) n++;
  return n;
}

bool userfs_get(uint16_t idx, ufs_entry_t *e)
{
  for (unsigned i = 0; i < USERFS_MAX_FILES; i++) {
    if (!slot[i].valid) continue;
    if (idx-- == 0) { *e = slot[i].e; return true; }
  }
  return false;
}

static slot_t *find_slot(const char *name)
{
  slot_t *best = 0;
  for (unsigned i = 0; i < USERFS_MAX_FILES; i++)
    if (slot[i].valid && strcmp(slot[i].e.name, name) == 0 && (!best || slot[i].e.seq > best->e.seq)) best = &slot[i];
  return best;
}

bool userfs_find(const char *name, ufs_entry_t *e)
{
  const slot_t *s = find_slot(name);
  if (!s) return false;
  if (e) *e = s->e;
  return true;
}

bool userfs_read(const ufs_entry_t *e, uint32_t off, uint8_t *buf, uint32_t n)
{
  if (off > e->size || n > e->size - off) return false;
  uint8_t sec[512];
  while (n) {
    uint32_t lba = e->lba + off / 512u, o = off % 512u, c = 512u - o;
    if (c > n) c = n;
    if (sd_read(lba, sec) != SD_OK) return false;
    memcpy(buf, sec + o, c);
    buf += c; off += c; n -= c;
  }
  return true;
}

uint32_t userfs_free_bytes(void)
{
  uint32_t total = sd_sectors();
  if (!s_mounted || total <= s_next_free) return 0;
  return (total - s_next_free) * 512u;
}

bool userfs_name_ok(const char *name)
{
  size_t n = strlen(name);
  if (n < 1u || n > USERFS_NAME_MAX) return false;
  for (size_t i = 0; i < n; i++) {
    char c = name[i];
    bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == ' ' || c == '.' || c == '_' || c == '-';
    if (!ok) return false;
  }
  return name[0] != ' ' && name[n - 1u] != ' ';
}

int userfs_begin(const char *name, uint32_t size)
{
  w_open = false;
  if (!s_mounted) return UFS_ERR_NOT_MOUNTED;
  if (!userfs_name_ok(name)) return UFS_ERR_BAD_NAME;
  bool have_slot = false, replacing = (find_slot(name) != 0);
  for (unsigned i = 0; i < USERFS_MAX_FILES; i++) if (!slot[i].valid) { have_slot = true; break; }
  if (!have_slot && !replacing) return UFS_ERR_TOO_MANY;
  uint32_t total = sd_sectors();
  if (total && s_next_free + sectors_for(size) > total) return UFS_ERR_NO_SPACE;
  strcpy(w_name, name);
  w_lba = s_next_free;
  w_size = size;
  w_open = true;
  return UFS_OK;
}

bool userfs_write_sector(uint32_t index, const uint8_t buf[512])
{
  if (!w_open || index >= sectors_for(w_size)) return false;
  return sd_write(w_lba + index, buf) == SD_OK;
}

void userfs_cancel(void) { w_open = false; }

bool userfs_commit(uint32_t crc)
{
  if (!w_open) return false;
  w_open = false;
  slot_t *old = find_slot(w_name);
  int free_i = -1;
  for (unsigned i = 0; i < USERFS_MAX_FILES; i++) if (!slot[i].valid) { free_i = (int)i; break; }
  if (free_i < 0 && old) free_i = (int)(old - slot);          /* directory full: the new entry takes the old one's place */
  if (free_i < 0) return false;
  uint32_t nd = (uint32_t)free_i / USERFS_PER_SECTOR;
  uint32_t od = old ? (uint32_t)(old - slot) / USERFS_PER_SECTOR : nd;
  if (old && od == nd) old->valid = false;                    /* same sector: one write does both changes at once */
  slot_t *n = &slot[free_i];
  memset(n, 0, sizeof(*n));
  strcpy(n->e.name, w_name);
  n->e.lba = w_lba; n->e.size = w_size; n->e.crc = crc; n->e.seq = ++s_seq;
  n->valid = true;
  bool ok = write_dir_sector(nd);                             /* the new file appears here */
  if (ok && old && od != nd) { old->valid = false; ok = write_dir_sector(od); }   /* then the old copy goes */
  recompute();
  return ok;
}

int userfs_delete(const char *name)
{
  if (!s_mounted) return UFS_ERR_NOT_MOUNTED;
  slot_t *s = find_slot(name);
  if (!s) return UFS_ERR_NOT_FOUND;
  s->valid = false;
  uint32_t d = (uint32_t)(s - slot) / USERFS_PER_SECTOR;
  bool ok = write_dir_sector(d);
  recompute();
  return ok ? UFS_OK : UFS_ERR_IO;
}
