// Declares hardware-specific functions

#ifndef MODEM_HAL_EFR32_H
#define MODEM_HAL_EFR32_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/* =========================================================
 * Hardware Initialization
 * ========================================================= */

/* Initialize modem GPIO pins and UART peripheral */
void modem_hal_init(void);

/* =========================================================
 * Power Control
 * ========================================================= */

/* Enable or disable the modem's 3.8 V power supply */
void modem_hal_set_power(bool enable);

/* Read the regulator power-good signal */
bool modem_hal_is_power_good(void);

/* Assert or release the modem PWRKEY signal */
void modem_hal_set_pwrkey(bool asserted);

/* Assert or release the modem RESET signal */
void modem_hal_set_reset(bool asserted);

/* =========================================================
 * UART Communication
 * ========================================================= */

/* Transmit a single byte over UART */
void modem_hal_uart_write_byte(uint8_t data);

/* Transmit multiple bytes over UART */
void modem_hal_uart_write(const uint8_t *data,
                          size_t length);

/* Transmit a null-terminated string over UART */
void modem_hal_uart_write_string(const char *str);

/* Check whether received UART data is available */
bool modem_hal_uart_available(void);

/* Read a byte with a specified timeout */
bool modem_hal_uart_read_byte(uint8_t *data,
                             uint32_t timeout_ms);

/* Discard pending received UART data */
void modem_hal_uart_flush_rx(void);

/* =========================================================
 * Timing Functions
 * ========================================================= */

/* Delay execution for a specified number of milliseconds */
void modem_hal_delay_ms(uint32_t delay_ms);

/* Return elapsed system time in milliseconds */
uint32_t modem_hal_get_tick_ms(void);

#endif /* MODEM_HAL_EFR32_H */