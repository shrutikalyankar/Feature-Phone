#ifndef FPAK_H
#define FPAK_H
#include <stdbool.h>
#include <stdint.h>

/* "FPAK" asset pack stored as raw sectors on the SD NAND (no filesystem).
 *
 *   sector 0           header (512 bytes, little endian)
 *       0  "FPAK"   4  version u16 (=1)   6  count u16   8  toc_lba u32 (=1)   12 data_lba u32 (=16)
 *       16 total_sectors u32   20 toc_crc u32 (CRC-32 of count*32 TOC bytes)   24 reserved   28 hdr_crc u32 (CRC-32 of bytes 0..27)
 *   sectors 1..15      TOC, 16 entries of 32 bytes: name[20] (0 terminated), lba u32, size u32, crc u32
 *   sectors 16..       file data, every file starts on a sector boundary
 *
 * All LBAs inside the pack are relative to FPAK_BASE_LBA.  The base leaves the first 1 MiB of the card
 * untouched (partition table / a FAT filesystem could live there later). */
#define FPAK_BASE_LBA   2048u
#define FPAK_NAME_LEN   20u
#define FPAK_TOC_SECTORS 15u
#define FPAK_DATA_LBA   16u

typedef struct {
  char     name[FPAK_NAME_LEN];
  uint32_t lba;        /* relative to FPAK_BASE_LBA */
  uint32_t size;       /* bytes */
  uint32_t crc;        /* CRC-32 (zlib) of the file bytes */
} fpak_entry_t;

uint32_t fpak_crc32(uint32_t crc, const uint8_t *d, uint32_t n);   /* start with crc = 0 */

bool     fpak_open(void);                 /* reads and validates the header + TOC; false if no valid pack */
uint16_t fpak_count(void);
uint32_t fpak_total_sectors(void);
bool     fpak_get(uint16_t index, fpak_entry_t *e);
bool     fpak_find(const char *name, fpak_entry_t *e);
bool     fpak_read(const fpak_entry_t *e, uint32_t offset, uint8_t *buf, uint32_t n);  /* byte-granular */
bool     fpak_verify(const fpak_entry_t *e);                       /* re-reads the file and checks its CRC */

#endif
