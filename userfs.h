#ifndef USERFS_H
#define USERFS_H
#include <stdbool.h>
#include <stdint.h>

/* A very small file store on the SD NAND for files that arrive over Bluetooth (contacts, songs, pictures...).
 * It is NOT a FAT filesystem: a PC cannot read the card directly. Layout (all LBAs are absolute 512-byte sectors):
 *
 *   USERFS_LBA          magic sector  "UFS1"
 *   USERFS_LBA + 1..8   directory: 8 sectors x 7 entries of 64 bytes, each sector ends with its CRC-32
 *   USERFS_LBA + 16 ... file data, every file starts on a sector boundary, files are written one after another
 *
 * It sits at 32 MiB so the asset pack (from 1 MiB, FPAK_BASE_LBA) has 31 MiB of room.
 * A new file is written first and only becomes visible when its directory entry is committed, so a power cut in
 * the middle of an upload leaves the old files untouched. Replacing a file keeps the highest "seq" entry.
 * Space of a replaced or deleted file is only reused if it was the last file; FORMAT gives everything back. */
#define USERFS_LBA         65536u
#define USERFS_DIR_SECTORS 8u
#define USERFS_PER_SECTOR  7u
#define USERFS_MAX_FILES   (USERFS_DIR_SECTORS * USERFS_PER_SECTOR)
#define USERFS_DATA_LBA    (USERFS_LBA + 16u)
#define USERFS_NAME_MAX    31u

typedef struct {
  char     name[USERFS_NAME_MAX + 1u];
  uint32_t lba;          /* first data sector (absolute) */
  uint32_t size;         /* bytes */
  uint32_t crc;          /* CRC-32 (zlib) of the file */
  uint32_t seq;
} ufs_entry_t;

bool     userfs_mount(void);                  /* false: no file store on the card yet (call userfs_format) */
bool     userfs_mounted(void);
bool     userfs_format(void);                 /* erases the directory only (data is simply forgotten) */
uint16_t userfs_count(void);                  /* visible files */
bool     userfs_get(uint16_t i, ufs_entry_t *e);
bool     userfs_find(const char *name, ufs_entry_t *e);
bool     userfs_read(const ufs_entry_t *e, uint32_t offset, uint8_t *buf, uint32_t n);
uint32_t userfs_free_bytes(void);

/* writing one file: begin -> write_sector(0..) in order -> commit */
bool userfs_name_ok(const char *name);        /* 1..31 chars: letters, digits, space . _ - */
int  userfs_begin(const char *name, uint32_t size);                 /* 0 ok, else UFS_ERR_* */
bool userfs_write_sector(uint32_t index, const uint8_t buf[512]);   /* index counted from the file's first sector */
bool userfs_commit(uint32_t crc);             /* makes the file visible, replacing an older one of the same name */
void userfs_cancel(void);
int  userfs_delete(const char *name);         /* 0 ok, UFS_ERR_NOT_FOUND ... */

enum { UFS_OK = 0, UFS_ERR_NOT_MOUNTED, UFS_ERR_BAD_NAME, UFS_ERR_NO_SPACE, UFS_ERR_TOO_MANY, UFS_ERR_NOT_FOUND, UFS_ERR_IO };

#endif
