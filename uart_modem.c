#include <stddef.h>
#include "uart_modem.h"
#include "em_device.h"
#include "em_cmu.h"
#include "em_gpio.h"
#include "em_eusart.h"

#define TX_PORT gpioPortB
#define TX_PIN  2u
#define RX_PORT gpioPortB
#define RX_PIN  3u

/* Received bytes go into this ring from the RX interrupt, so nothing is lost while the main loop is busy
 * (drawing a screen or copying a picture from the MMC can take a few milliseconds; the hardware FIFO alone
 * holds only about 1.4 ms of data at 115200 baud). */
#define RX_RING 1024u
static volatile uint8_t  rx_buf[RX_RING];
static volatile uint16_t rx_head, rx_tail;
static volatile uint32_t rx_dropped;

void EUSART0_RX_IRQHandler(void)
{
  while (EUSART0->STATUS & EUSART_STATUS_RXFL) {
    uint8_t c = (uint8_t)EUSART0->RXDATA;
    uint16_t next = (uint16_t)((rx_head + 1u) % RX_RING);
    if (next != rx_tail) { rx_buf[rx_head] = c; rx_head = next; }
    else rx_dropped++;
  }
  EUSART_IntClear(EUSART0, EUSART_IF_RXFL | EUSART_IF_RXOF);
}

void uart_modem_init(void)
{
  CMU_ClockEnable(cmuClock_GPIO, true);
  CMU_ClockSelectSet(cmuClock_EM01GRPCCLK, cmuSelect_HFRCODPLL);
  CMU_ClockEnable(cmuClock_EUSART0, true);

  GPIO_PinModeSet(TX_PORT, TX_PIN, gpioModePushPull, 1);
  GPIO_PinModeSet(RX_PORT, RX_PIN, gpioModeInput, 0);   /* no pull: TXB0108 drives it */

  GPIO->EUSARTROUTE[0].TXROUTE = (TX_PORT << _GPIO_EUSART_TXROUTE_PORT_SHIFT)
                               | (TX_PIN  << _GPIO_EUSART_TXROUTE_PIN_SHIFT);
  GPIO->EUSARTROUTE[0].RXROUTE = (RX_PORT << _GPIO_EUSART_RXROUTE_PORT_SHIFT)
                               | (RX_PIN  << _GPIO_EUSART_RXROUTE_PIN_SHIFT);
  GPIO->EUSARTROUTE[0].ROUTEEN = GPIO_EUSART_ROUTEEN_TXPEN | GPIO_EUSART_ROUTEEN_RXPEN;

  EUSART_UartInit_TypeDef init = EUSART_UART_INIT_DEFAULT_HF;
  init.baudrate = 115200;
  EUSART_UartInitHf(EUSART0, &init);

  rx_head = rx_tail = 0;
  EUSART_IntClear(EUSART0, EUSART_IF_RXFL | EUSART_IF_RXOF);
  EUSART_IntEnable(EUSART0, EUSART_IEN_RXFL);
  NVIC_ClearPendingIRQ(EUSART0_RX_IRQn);
  NVIC_EnableIRQ(EUSART0_RX_IRQn);
}

void uart_modem_putc(uint8_t c) { EUSART_Tx(EUSART0, c); }

void uart_modem_puts(const char *s) { while (*s) uart_modem_putc((uint8_t)*s++); }

bool uart_modem_getc(uint8_t *c)
{
  if (rx_tail == rx_head) return false;
  *c = rx_buf[rx_tail];
  rx_tail = (uint16_t)((rx_tail + 1u) % RX_RING);
  return true;
}

void uart_modem_flush(void)
{
  NVIC_DisableIRQ(EUSART0_RX_IRQn);
  rx_tail = rx_head;
  NVIC_EnableIRQ(EUSART0_RX_IRQn);
}

uint32_t uart_modem_dropped(void) { return rx_dropped; }
