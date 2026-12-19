#ifndef XFER_H
#define XFER_H
#include <stdbool.h>
#include <stdint.h>

/* File-transfer protocol that runs over two GATT characteristics (see ble.c / gatt_configuration.btconf).
 * This module knows nothing about Bluetooth: ble.c feeds it the bytes that arrive and sends what it hands back,
 * which also lets it be tested on a PC.
 *
 *  CTRL  (write)                  commands from the PC, first byte = command
 *  DATA  (write without response) file bytes, in order, no header
 *  STATUS(notify)                 replies: byte 0 = command echo, byte 1 = result code (0 = OK), then data
 *
 *  0x01 PUT    [01][size u32][crc32 u32][name...]   reply [01][code][block u16]   then send DATA in blocks of <= block bytes;
 *                                                    after EACH block wait for the ACK before sending the next one
 *       ACK    [10][00][bytes received u32]
 *       DONE   [11][00][size u32][crc32 u32]       file verified and stored
 *  0x03 LIST   -                                    one reply per file: [03][00][index][count][size u32][name...]; no files: [03][00][00][00]
 *  0x04 DELETE [04][name...]                        reply [04][code]
 *  0x05 INFO   -                                    reply [05][00][files u8][free KiB u32][block u16][mounted u8]
 *  0x06 ABORT  -                                    reply [06][00]
 *  0x07 FORMAT [07]['F']['M']['T']['!']             erases the file directory, reply [07][code]
 *  Errors (code): 1 bad command, 2 busy, 3 no card/file store (send FORMAT), 4 no space, 5 bad name, 6 CRC mismatch,
 *                 7 card write error, 8 protocol error (too much data, data before PUT, block not acknowledged), 9 not found,
 *                 10 too many files, 11 timeout.  An error during a transfer also ends it: nothing is stored. */
#define XFER_BLOCK        4096u
#define XFER_TIMEOUT_MS   20000u

enum { XE_OK = 0, XE_BAD_CMD, XE_BUSY, XE_NO_FS, XE_NO_SPACE, XE_BAD_NAME, XE_CRC, XE_WRITE, XE_PROTOCOL, XE_NOT_FOUND, XE_TOO_MANY, XE_TIMEOUT };

/* provided by ble.c (or the test): send one STATUS notification */
extern void xfer_notify(const uint8_t *d, uint8_t n);
extern uint32_t xfer_now_ms(void);

void        xfer_init(void);                       /* mounts the file store */
void        xfer_on_ctrl(const uint8_t *d, uint16_t n);
void        xfer_on_data(const uint8_t *d, uint16_t n);
void        xfer_on_disconnect(void);              /* aborts a transfer in progress */
void        xfer_task(void);                       /* writes a full block to the card and acknowledges it */
bool        xfer_active(void);
uint8_t     xfer_percent(void);                    /* 0..100 of the current/last upload */
const char *xfer_name(void);                       /* name of the file being received */
uint8_t     xfer_last_error(void);                 /* 0 = none */
uint32_t    xfer_changes(void);                // counts uploads, deletes and formats (other modules reload what they show)
uint32_t    xfer_files_received(void);             /* uploads completed since boot */

#endif
