#include "spi_bus.h"
#include <stddef.h>
#include "em_device.h"
#include "em_cmu.h"
#include "em_gpio.h"
#if SPI_USE_HW
#include "em_eusart.h"
#endif

#define SCK_PORT  gpioPortD
#define SCK_PIN   2u
#define MOSI_PORT gpioPortD
#define MOSI_PIN  3u
#define MISO_PORT gpioPortD
#define MISO_PIN  4u

/* ---- delays (DWT cycle counter) ---- */
void spi_delay_ms(uint32_t ms)
{
  uint32_t ticks = (SystemCoreClockGet() / 1000u) * ms;
  uint32_t t0 = DWT->CYCCNT;
  while ((DWT->CYCCNT - t0) < ticks) { }
}

/* ---- chip selects and the two control pins ---- */
void spi_cs(bool active)    { if (active) GPIO_PinOutClear(gpioPortC, 7); else GPIO_PinOutSet(gpioPortC, 7); }
void spi_sd_cs(bool active) { if (active) GPIO_PinOutClear(gpioPortC, 8); else GPIO_PinOutSet(gpioPortC, 8); }
void disp_pd(bool run)      { if (run) GPIO_PinOutSet(gpioPortC, 9); else GPIO_PinOutClear(gpioPortC, 9); }
bool disp_int_level(void)   { return GPIO_PinInGet(gpioPortC, 0) != 0; }

#if SPI_USE_HW
/* =====================  hardware SPI on EUSART1  ===================== */

#ifdef SPI_HW_OVERRIDE
#include "spi_hw_override.h"                       /* PC test builds only */
#else
#define HW_STATUS()   (EUSART1->STATUS)
#define HW_TX(b)      (EUSART1->TXDATA = (uint32_t)(b))
#define HW_RX()       ((uint8_t)EUSART1->RXDATA)
#endif

static void hw_init(void)
{
  CMU_ClockEnable(cmuClock_GPIO, true);
  CMU_ClockSelectSet(cmuClock_EM01GRPCCLK, cmuSelect_HFRCODPLL);
  CMU_ClockEnable(cmuClock_EUSART1, true);

  GPIO_PinModeSet(SCK_PORT,  SCK_PIN,  gpioModePushPull, 0);
  GPIO_PinModeSet(MOSI_PORT, MOSI_PIN, gpioModePushPull, 0);
  GPIO_PinModeSet(MISO_PORT, MISO_PIN, gpioModeInput, 0);

  GPIO->EUSARTROUTE[1].TXROUTE   = (MOSI_PORT << _GPIO_EUSART_TXROUTE_PORT_SHIFT)   | (MOSI_PIN << _GPIO_EUSART_TXROUTE_PIN_SHIFT);
  GPIO->EUSARTROUTE[1].RXROUTE   = (MISO_PORT << _GPIO_EUSART_RXROUTE_PORT_SHIFT)   | (MISO_PIN << _GPIO_EUSART_RXROUTE_PIN_SHIFT);
  GPIO->EUSARTROUTE[1].SCLKROUTE = (SCK_PORT  << _GPIO_EUSART_SCLKROUTE_PORT_SHIFT) | (SCK_PIN  << _GPIO_EUSART_SCLKROUTE_PIN_SHIFT);
  GPIO->EUSARTROUTE[1].ROUTEEN   = GPIO_EUSART_ROUTEEN_TXPEN | GPIO_EUSART_ROUTEEN_RXPEN | GPIO_EUSART_ROUTEEN_SCLKPEN;

  /* The SDK's default SPI settings are LEAST significant bit first and automatic chip select.
   * Both the BT815 and the SD card need MOST significant bit first, and our chip selects are plain GPIOs. */
  EUSART_SpiAdvancedInit_TypeDef adv = EUSART_SPI_ADVANCED_INIT_DEFAULT;
  adv.msbFirst     = true;
  adv.autoCsEnable = false;

  EUSART_SpiInit_TypeDef init = EUSART_SPI_MASTER_INIT_DEFAULT_HF;   /* master, 8 bits, mode 0 (idle low, sample on rising edge) */
  init.bitRate = SPI_FAST_HZ;
  init.advancedSettings = &adv;
  EUSART_SpiInit(EUSART1, &init);
}

void spi_set_slow(bool slow) { EUSART_BaudrateSet(EUSART1, 0, slow ? SPI_SLOW_HZ : SPI_FAST_HZ); }

uint8_t spi_xfer(uint8_t out)
{
  while (!(HW_STATUS() & EUSART_STATUS_TXFL)) { }
  HW_TX(out);
  while (!(HW_STATUS() & EUSART_STATUS_RXFL)) { }
  return HW_RX();
}

/* keep at most two bytes in flight so the receive FIFO can never overflow */
void spi_write_buf(const uint8_t *d, uint32_t n)
{
  uint32_t sent = 0, got = 0;
  while (got < n) {
    if (sent < n && (sent - got) < 2u && (HW_STATUS() & EUSART_STATUS_TXFL)) HW_TX(d[sent++]);
    if (HW_STATUS() & EUSART_STATUS_RXFL) { (void)HW_RX(); got++; }
  }
}

void spi_read_buf(uint8_t *d, uint32_t n)
{
  uint32_t sent = 0, got = 0;
  while (got < n) {
    if (sent < n && (sent - got) < 2u && (HW_STATUS() & EUSART_STATUS_TXFL)) { HW_TX(0xFF); sent++; }
    if (HW_STATUS() & EUSART_STATUS_RXFL) d[got++] = HW_RX();
  }
}

#else
/* =====================  bit-banged fallback  ===================== */

static uint32_t s_half;                            /* extra delay cycles per half clock, 0 = full speed */

static void half_delay(void)
{
  if (!s_half) return;
  uint32_t t0 = DWT->CYCCNT;
  while ((DWT->CYCCNT - t0) < s_half) { }
}

static void hw_init(void)
{
  GPIO_PinModeSet(SCK_PORT,  SCK_PIN,  gpioModePushPull, 0);
  GPIO_PinModeSet(MOSI_PORT, MOSI_PIN, gpioModePushPull, 0);
  GPIO_PinModeSet(MISO_PORT, MISO_PIN, gpioModeInput, 0);
  s_half = 0;
}

void spi_set_slow(bool slow) { s_half = slow ? (SystemCoreClockGet() / (2u * SPI_SLOW_HZ) + 1u) : 0u; }

uint8_t spi_xfer(uint8_t out)
{
  uint8_t in = 0;
  for (int i = 7; i >= 0; i--) {
    if (out & (1u << i)) GPIO_PinOutSet(MOSI_PORT, MOSI_PIN); else GPIO_PinOutClear(MOSI_PORT, MOSI_PIN);
    half_delay();
    GPIO_PinOutSet(SCK_PORT, SCK_PIN);                    /* rising edge: slave samples MOSI */
    half_delay();
    in = (uint8_t)((in << 1) | (GPIO_PinInGet(MISO_PORT, MISO_PIN) ? 1u : 0u));
    GPIO_PinOutClear(SCK_PORT, SCK_PIN);
  }
  return in;
}

void spi_write_buf(const uint8_t *d, uint32_t n) { while (n--) spi_xfer(*d++); }
void spi_read_buf(uint8_t *d, uint32_t n)        { while (n--) *d++ = spi_xfer(0xFF); }
#endif

void spi_bus_init(void)
{
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;        /* cycle counter for delays (idempotent) */
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

  GPIO_PinModeSet(gpioPortC, 8, gpioModePushPull, 1);    /* SD_NAND_CS idle high   */
  GPIO_PinModeSet(gpioPortC, 7, gpioModePushPull, 1);    /* DISP_CS_N idle high    */
  GPIO_PinModeSet(gpioPortC, 0, gpioModeInput, 0);       /* DISP_INT_N (47k pull-up on board) */
  GPIO_PinModeSet(gpioPortC, 9, gpioModePushPull, 0);    /* DISP_PD_N low = BT815 powered down */
  hw_init();
}
