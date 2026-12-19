#ifndef UART_MODEM_H
#define UART_MODEM_H
#include <stdbool.h>
#include <stdint.h>

/* EUSART0 <-> SIM7600 through the TXB0108 level shifter.
 *   MCU TX = PB02 (pin 19)  -> MODEM_RX_3V3 -> modem RXD
 *   MCU RX = PB03 (pin 18)  <- MODEM_TX_3V3 <- modem TXD
 * 115200 8N1, no flow control (RTS/CTS are not wired on this board).
 * Receiving is interrupt driven (EUSART0_RX_IRQHandler) into a 1 KiB ring.  */
void uart_modem_init(void);
void uart_modem_putc(uint8_t c);
void uart_modem_puts(const char *s);
bool uart_modem_getc(uint8_t *c);    /* false if nothing waiting */
void uart_modem_flush(void);         /* discard anything received so far */
uint32_t uart_modem_dropped(void);   /* bytes lost because the receive ring was full */

#endif
