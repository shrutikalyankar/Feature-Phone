#ifndef SPI_BUS_H
#define SPI_BUS_H
#include <stdbool.h>
#include <stdint.h>

/* SPI master shared by the BT815 (CS = PC07) and the SD NAND (CS = PC08).
 *   SPI_SCK = PD02   SPI_MOSI = PD03   SPI_MISO = PD04      (schematic: "MCU EUSART1 Interface")
 *   DISP_PD_N = PC09   DISP_INT_N = PC00 (input)
 *
 * SPI_USE_HW 1 = hardware SPI on EUSART1 (fast, MSB first, mode 0)
 * SPI_USE_HW 0 = bit-banged on the same pins (slow, but needs no peripheral set-up: the fallback)
 * Change it here or pass -DSPI_USE_HW=0 to the compiler. */
#ifndef SPI_USE_HW
#define SPI_USE_HW 1
#endif

#define SPI_FAST_HZ  8000000u    /* normal speed (BT815 start-up must stay <= 11 MHz; SD NAND allows 25 MHz) */
#define SPI_SLOW_HZ   400000u    /* SD card initialisation (must be <= 400 kHz) */

void    spi_bus_init(void);                      /* pins + peripheral, call once at start; leaves BT815 in power-down */
void    spi_cs(bool active);                     /* BT815 chip select: true = CS low (selected) */
void    spi_sd_cs(bool active);                  /* SD NAND chip select (PC08) */
uint8_t spi_xfer(uint8_t out);                   /* shift one byte out, return the byte read back */
void    spi_write_buf(const uint8_t *d, uint32_t n);   /* bulk write (read-back ignored) */
void    spi_read_buf(uint8_t *d, uint32_t n);          /* bulk read (sends 0xFF) */
void    spi_set_slow(bool slow);                 /* true = SPI_SLOW_HZ for card start-up, false = SPI_FAST_HZ */
void    spi_delay_ms(uint32_t ms);               /* blocking delay on the DWT cycle counter */
void    disp_pd(bool run);                       /* DISP_PD_N: true = BT815 running, false = power-down */
bool    disp_int_level(void);                    /* DISP_INT_N pin level (low = BT815 interrupt active) */

#endif
