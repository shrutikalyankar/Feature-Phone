#include "sdspi.h"
#include "spi_bus.h"
#include "em_device.h"

static bool     s_hc;
static uint32_t s_sectors;

static void sel(void)   { spi_sd_cs(true); }
static void desel(void) { spi_sd_cs(false); spi_xfer(0xFF); }   /* extra clocks release the card's DO */

/* wait until the card releases DO (reads 0xFF); false on timeout */
static bool wait_ready(uint32_t timeout_ms)
{
  for (uint32_t ms = 0; ms <= timeout_ms; ms++) {
    for (int i = 0; i < 32; i++) if (spi_xfer(0xFF) == 0xFFu) return true;
    spi_delay_ms(1);
  }
  return false;
}

/* send a command frame (card already selected); returns R1, or 0xFF if none arrived */
static uint8_t cmd(uint8_t c, uint32_t arg, uint8_t crc)
{
  spi_xfer(0xFF);
  spi_xfer((uint8_t)(0x40u | c));
  spi_xfer((uint8_t)(arg >> 24)); spi_xfer((uint8_t)(arg >> 16));
  spi_xfer((uint8_t)(arg >> 8));  spi_xfer((uint8_t)arg);
  spi_xfer(crc);
  for (int i = 0; i < 16; i++) {
    uint8_t r = spi_xfer(0xFF);
    if (!(r & 0x80u)) return r;
  }
  return 0xFF;
}

static uint8_t acmd(uint8_t c, uint32_t arg)
{
  cmd(55, 0, 0x65);
  return cmd(c, arg, 0x77);
}

/* read the 0xFE data token, then n bytes + 2 CRC bytes */
static bool read_data(uint8_t *buf, uint32_t n)
{
  uint8_t tok = 0xFF;
  for (uint32_t ms = 0; ms < 250; ms++) {
    for (int i = 0; i < 64; i++) { tok = spi_xfer(0xFF); if (tok != 0xFFu) break; }
    if (tok != 0xFFu) break;
    spi_delay_ms(1);
  }
  if (tok != 0xFEu) return false;
  spi_read_buf(buf, n);
  spi_xfer(0xFF); spi_xfer(0xFF);                   /* CRC (ignored) */
  return true;
}

static void parse_csd(const uint8_t *csd)
{
  if ((csd[0] >> 6) == 1u) {                         /* CSD v2 (SDHC) */
    uint32_t c_size = ((uint32_t)(csd[7] & 0x3Fu) << 16) | ((uint32_t)csd[8] << 8) | csd[9];
    s_sectors = (c_size + 1u) * 1024u;
  } else {                                           /* CSD v1 (standard capacity) */
    uint32_t c_size = ((uint32_t)(csd[6] & 3u) << 10) | ((uint32_t)csd[7] << 2) | (csd[8] >> 6);
    uint32_t mult   = ((uint32_t)(csd[9] & 3u) << 1) | (csd[10] >> 7);
    uint32_t bl     = csd[5] & 15u;
    uint64_t bytes  = ((uint64_t)(c_size + 1u) << (mult + 2u)) << bl;
    s_sectors = (uint32_t)(bytes / 512u);
  }
}

sd_status_t sd_init(void)
{
  s_hc = false; s_sectors = 0;
  /* the card must be initialised with a clock of 400 kHz or less */
  spi_set_slow(true);

  spi_sd_cs(false);
  spi_delay_ms(5);
  for (int i = 0; i < 10; i++) spi_xfer(0xFF);       /* >= 74 clocks with CS high */

  /* CMD0: go idle; this (with CS low) is what selects SPI mode */
  uint8_t r = 0xFF;
  for (int tries = 0; tries < 10 && r != 0x01u; tries++) {
    sel(); r = cmd(0, 0, 0x95); desel();
    if (r != 0x01u) spi_delay_ms(10);
  }
  if (r != 0x01u) { spi_set_slow(false); return SD_ERR_NO_CARD; }

  /* CMD8: voltage check (SD v2 cards) */
  bool v2 = false;
  sel(); r = cmd(8, 0x000001AAu, 0x87);
  if (r == 0x01u) {
    uint8_t ocr[4];
    for (int i = 0; i < 4; i++) ocr[i] = spi_xfer(0xFF);
    desel();
    if (ocr[2] != 0x01u || ocr[3] != 0xAAu) { spi_set_slow(false); return SD_ERR_CMD8; }
    v2 = true;
  } else desel();                                    /* old/illegal-command card: SD v1 */

  /* ACMD41: start initialisation (ask for high capacity if v2) */
  bool ready = false;
  for (int i = 0; i < 300; i++) {                    /* up to ~3 s */
    sel(); r = acmd(41, v2 ? 0x40000000u : 0u); desel();
    if (r == 0x00u) { ready = true; break; }
    spi_delay_ms(10);
  }
  if (!ready) { spi_set_slow(false); return SD_ERR_INIT; }

  /* CMD58: read OCR, bit 30 = CCS (block addressing) */
  if (v2) {
    sel(); r = cmd(58, 0, 0xFD);
    if (r != 0x00u) { desel(); spi_set_slow(false); return SD_ERR_OCR; }
    uint8_t ocr[4];
    for (int i = 0; i < 4; i++) ocr[i] = spi_xfer(0xFF);
    desel();
    s_hc = (ocr[0] & 0x40u) != 0;
  }
  if (!s_hc) { sel(); r = cmd(16, 512, 0x15); desel(); }   /* byte-addressed cards: force 512-byte blocks */

  /* CMD9: capacity (informational) */
  uint8_t csd[16];
  sel(); r = cmd(9, 0, 0xAF);
  if (r == 0x00u && read_data(csd, 16)) parse_csd(csd);
  desel();

  spi_set_slow(false);                            /* full speed from here on */
  return SD_OK;
}

bool     sd_is_hc(void)   { return s_hc; }
uint32_t sd_sectors(void) { return s_sectors; }

sd_status_t sd_read(uint32_t lba, uint8_t buf[512])
{
  sel();
  uint8_t r = cmd(17, s_hc ? lba : lba * 512u, 0xFF);
  bool ok = (r == 0x00u) && read_data(buf, 512);
  desel();
  return ok ? SD_OK : SD_ERR_READ;
}

sd_status_t sd_write(uint32_t lba, const uint8_t buf[512])
{
  sel();
  if (!wait_ready(500)) { desel(); return SD_ERR_BUSY; }
  uint8_t r = cmd(24, s_hc ? lba : lba * 512u, 0xFF);
  if (r != 0x00u) { desel(); return SD_ERR_WRITE; }
  spi_xfer(0xFF);
  spi_xfer(0xFE);                                    /* start-of-data token */
  spi_write_buf(buf, 512);
  spi_xfer(0xFF); spi_xfer(0xFF);                    /* dummy CRC */
  uint8_t resp = spi_xfer(0xFF) & 0x1Fu;             /* data response: xxx00101 = accepted */
  if (resp != 0x05u) { desel(); return SD_ERR_WRITE; }
  if (!wait_ready(1000)) { desel(); return SD_ERR_BUSY; }
  desel();

  sel(); r = cmd(13, 0, 0xFF); uint8_t r2 = spi_xfer(0xFF); desel();   /* status: any error bit? */
  return (r == 0x00u && r2 == 0x00u) ? SD_OK : SD_ERR_WRITE;
}

const char *sd_err_text(sd_status_t s)
{
  switch (s) {
    case SD_OK:          return "ok";
    case SD_ERR_NO_CARD: return "no answer from the card (check R129/R130 power, R85 CS, R87 SCK, R89 MOSI, R88 MISO)";
    case SD_ERR_CMD8:    return "card gave a bad answer to CMD8";
    case SD_ERR_INIT:    return "card never finished initialising";
    case SD_ERR_OCR:     return "could not read the card's OCR";
    case SD_ERR_READ:    return "read failed";
    case SD_ERR_WRITE:   return "write failed";
    default:             return "card stayed busy";
  }
}
