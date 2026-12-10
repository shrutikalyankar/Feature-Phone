#include <string.h>
#include "fpak.h"
#include "sdspi.h"

static uint16_t     s_count;
static uint32_t     s_total;
static fpak_entry_t s_toc[240];
static uint8_t      s_sec[512];
static uint32_t     s_sec_lba = 0xFFFFFFFFu;     /* absolute LBA currently held in s_sec */

static uint32_t crc_tab[256];
static bool     crc_ready;

uint32_t fpak_crc32(uint32_t crc, const uint8_t *d, uint32_t n)
{
  if (!crc_ready) {
    for (uint32_t i = 0; i < 256; i++) {
      uint32_t c = i;
      for (int k = 0; k < 8; k++) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
      crc_tab[i] = c;
    }
    crc_ready = true;
  }
  crc = ~crc;
  while (n--) crc = crc_tab[(crc ^ *d++) & 0xFFu] ^ (crc >> 8);
  return ~crc;
}

static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }

static bool load_sector(uint32_t abs_lba)
{
  if (s_sec_lba == abs_lba) return true;
  if (sd_read(abs_lba, s_sec) != SD_OK) { s_sec_lba = 0xFFFFFFFFu; return false; }
  s_sec_lba = abs_lba;
  return true;
}

bool fpak_open(void)
{
  s_count = 0; s_total = 0; s_sec_lba = 0xFFFFFFFFu;
  if (!load_sector(FPAK_BASE_LBA)) return false;
  const uint8_t *h = s_sec;
  if (memcmp(h, "FPAK", 4) != 0) return false;
  if (rd16(h + 4) != 1u) return false;
  if (fpak_crc32(0, h, 28) != rd32(h + 28)) return false;
  uint16_t count = rd16(h + 6);
  if (count == 0 || count > 240u) return false;
  if (rd32(h + 8) != 1u || rd32(h + 12) != FPAK_DATA_LBA) return false;
  uint32_t total = rd32(h + 16), toc_crc = rd32(h + 20);

  /* TOC: 16 entries per sector */
  uint32_t crc = 0;
  uint32_t bytes = (uint32_t)count * 32u;
  for (uint16_t i = 0; i < count; i++) {
    uint32_t sector = 1u + (uint32_t)i / 16u;
    if (!load_sector(FPAK_BASE_LBA + sector)) return false;
    const uint8_t *e = s_sec + (i % 16u) * 32u;
    memcpy(s_toc[i].name, e, FPAK_NAME_LEN);
    s_toc[i].name[FPAK_NAME_LEN - 1u] = 0;
    s_toc[i].lba  = rd32(e + 20);
    s_toc[i].size = rd32(e + 24);
    s_toc[i].crc  = rd32(e + 28);
    crc = fpak_crc32(crc, e, 32);
  }
  (void)bytes;
  if (crc != toc_crc) return false;
  s_count = count; s_total = total;
  return true;
}

uint16_t fpak_count(void)         { return s_count; }
uint32_t fpak_total_sectors(void) { return s_total; }

bool fpak_get(uint16_t i, fpak_entry_t *e)
{
  if (i >= s_count) return false;
  *e = s_toc[i];
  return true;
}

bool fpak_find(const char *name, fpak_entry_t *e)
{
  for (uint16_t i = 0; i < s_count; i++)
    if (strncmp(s_toc[i].name, name, FPAK_NAME_LEN) == 0) { *e = s_toc[i]; return true; }
  return false;
}

bool fpak_read(const fpak_entry_t *e, uint32_t offset, uint8_t *buf, uint32_t n)
{
  if (offset + n > e->size) return false;
  while (n) {
    uint32_t lba = FPAK_BASE_LBA + e->lba + offset / 512u;
    uint32_t in  = offset % 512u;
    uint32_t chunk = 512u - in; if (chunk > n) chunk = n;
    if (!load_sector(lba)) return false;
    memcpy(buf, s_sec + in, chunk);
    buf += chunk; offset += chunk; n -= chunk;
  }
  return true;
}

bool fpak_verify(const fpak_entry_t *e)
{
  uint8_t b[512];
  uint32_t crc = 0;
  for (uint32_t off = 0; off < e->size; off += 512u) {
    uint32_t n = e->size - off; if (n > 512u) n = 512u;
    if (!fpak_read(e, off, b, n)) return false;
    crc = fpak_crc32(crc, b, n);
  }
  return crc == e->crc;
}
