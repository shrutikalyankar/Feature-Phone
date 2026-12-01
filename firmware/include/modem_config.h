// Defines GPIO pins, UART settings and timeout values

#ifndef MODEM_CONFIG_H
#define MODEM_CONFIG_H

#include "em_gpio.h"
#include "em_eusart.h"

/* =========================================================
 * SIM7600NA-H Modem Configuration
 * ========================================================= */

/* UART peripheral configuration */
#define MODEM_UART              EUSART0
#define MODEM_UART_BAUDRATE     115200U

/* UART transmit: MCU -> Modem */
#define MODEM_UART_TX_PORT      gpioPortB
#define MODEM_UART_TX_PIN       2U

/* UART receive: Modem -> MCU */
#define MODEM_UART_RX_PORT      gpioPortB
#define MODEM_UART_RX_PIN       3U

/* Modem power supply enable */
#define MODEM_PWR_PORT          gpioPortD
#define MODEM_PWR_PIN           0U

/* Modem power-good input */
#define MODEM_PG_PORT           gpioPortD
#define MODEM_PG_PIN            1U

/* Modem power key control */
#define MODEM_PWRKEY_PORT       gpioPortA
#define MODEM_PWRKEY_PIN        6U

/* Modem hardware reset control */
#define MODEM_RST_PORT          gpioPortA
#define MODEM_RST_PIN           7U

/* =========================================================
 * Timing Configuration (milliseconds)
 * Preliminary values for firmware development
 * ========================================================= */

#define MODEM_POWER_GOOD_TIMEOUT_MS  1000U
#define MODEM_POWER_STABLE_MS        100U
#define MODEM_PWRKEY_PULSE_MS        500U
#define MODEM_BOOT_TIMEOUT_MS        30000U

/* AT command timeouts */
#define MODEM_AT_TIMEOUT_MS          2000U
#define MODEM_NETWORK_TIMEOUT_MS     60000U
#define MODEM_CALL_TIMEOUT_MS        10000U
#define MODEM_SMS_TIMEOUT_MS         60000U

/* =========================================================
 * Buffer Configuration
 * ========================================================= */

#define MODEM_RX_BUFFER_SIZE    1024U
#define MODEM_TX_BUFFER_SIZE    256U
#define MODEM_PHONE_NUMBER_MAX  32U
#define MODEM_SMS_MAX_LENGTH    160U

#endif /* MODEM_CONFIG_H */
