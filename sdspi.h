#ifndef SDSPI_H
#define SDSPI_H
#include <stdbool.h>
#include <stdint.h>

/* MK SD NAND (U14, MKDV4GCL-ABB) used in SD *SPI mode* on the shared SPI bus:
 *   CS = SD_NAND_CS (PC08, card pin DAT3), SCK = PD02, MOSI = PD03 (card CMD), MISO = PD04 (card DAT0).
 * Call spi_bus_init() once before sd_init(). The BT815 must be idle (its CS high) while the card is used. */
typedef enum {
  SD_OK = 0,
  SD_ERR_NO_CARD,      /* no answer to CMD0: power (R129/R130), CS (R85), SCK (R87), MOSI (R89), MISO (R88) */
  SD_ERR_CMD8,         /* answered CMD0 but gave a bad CMD8 echo */
  SD_ERR_INIT,         /* ACMD41 never finished */
  SD_ERR_OCR,          /* CMD58 failed */
  SD_ERR_READ,
  SD_ERR_WRITE,
  SD_ERR_BUSY          /* card stayed busy after a write */
} sd_status_t;

sd_status_t sd_init(void);                          /* ~100 ms; leaves the bus at full speed */
bool        sd_is_hc(void);                         /* true = block addressed (SDHC), false = byte addressed */
uint32_t    sd_sectors(void);                       /* capacity in 512-byte sectors, 0 if unknown */
sd_status_t sd_read(uint32_t lba, uint8_t buf[512]);
sd_status_t sd_write(uint32_t lba, const uint8_t buf[512]);
const char *sd_err_text(sd_status_t s);

#endif
