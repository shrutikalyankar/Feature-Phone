// Implements UART communication, GPIO control and modem power sequencing

#include "modem_hal_efr32.h"
#include "modem_config.h"

#include "em_gpio.h"
#include "em_eusart.h"
#include "sl_clock_manager.h"
#include "sl_sleeptimer.h"

/* EUSART0 routing index */
#define MODEM_UART_INDEX  0U

/* Preliminary MCU-side control signal polarity */
#define MODEM_PWR_ACTIVE_LEVEL     1U
#define MODEM_PG_ACTIVE_LEVEL      1U
#define MODEM_PWRKEY_ACTIVE_LEVEL  1U
#define MODEM_RST_ACTIVE_LEVEL     1U

/* =========================================================
 * Internal GPIO Helper
 * ========================================================= */

static void set_control_pin(GPIO_Port_TypeDef port,
                            unsigned int pin,
                            bool asserted,
                            unsigned int active_level)
{
    bool level = asserted ? active_level : !active_level;

    if (level)
    {
        GPIO_PinOutSet(port, pin);
    }
    else
    {
        GPIO_PinOutClear(port, pin);
    }
}

/* =========================================================
 * Hardware Initialization
 * ========================================================= */

void modem_hal_init(void)
{
    /* Enable peripheral clocks */
    sl_clock_manager_enable_bus_clock(SL_BUS_CLOCK_GPIO);
    sl_clock_manager_enable_bus_clock(SL_BUS_CLOCK_EUSART0);

    /* Configure modem power enable: initially disabled */
    GPIO_PinModeSet(MODEM_PWR_PORT,
                    MODEM_PWR_PIN,
                    gpioModePushPull,
                    !MODEM_PWR_ACTIVE_LEVEL);

    /* Configure power-good input */
    GPIO_PinModeSet(MODEM_PG_PORT,
                    MODEM_PG_PIN,
                    gpioModeInput,
                    0);

    /* Configure PWRKEY: initially released */
    GPIO_PinModeSet(MODEM_PWRKEY_PORT,
                    MODEM_PWRKEY_PIN,
                    gpioModePushPull,
                    !MODEM_PWRKEY_ACTIVE_LEVEL);

    /* Configure RESET: initially released */
    GPIO_PinModeSet(MODEM_RST_PORT,
                    MODEM_RST_PIN,
                    gpioModePushPull,
                    !MODEM_RST_ACTIVE_LEVEL);

    /* Configure UART TX: idle high */
    GPIO_PinModeSet(MODEM_UART_TX_PORT,
                    MODEM_UART_TX_PIN,
                    gpioModePushPull,
                    1);

    /* Configure UART RX */
    GPIO_PinModeSet(MODEM_UART_RX_PORT,
                    MODEM_UART_RX_PIN,
                    gpioModeInput,
                    0);

    /* Configure EUSART0 for asynchronous UART */
    EUSART_UartInit_TypeDef uart_init =
        EUSART_UART_INIT_DEFAULT_HF;

    uart_init.baudrate = MODEM_UART_BAUDRATE;

    EUSART_UartInitHf(MODEM_UART, &uart_init);

    /* Route UART TX to the selected GPIO pin */
    GPIO->EUSARTROUTE[MODEM_UART_INDEX].TXROUTE =
        ((uint32_t)MODEM_UART_TX_PORT
         << _GPIO_EUSART_TXROUTE_PORT_SHIFT)
        |
        ((uint32_t)MODEM_UART_TX_PIN
         << _GPIO_EUSART_TXROUTE_PIN_SHIFT);

    /* Route UART RX to the selected GPIO pin */
    GPIO->EUSARTROUTE[MODEM_UART_INDEX].RXROUTE =
        ((uint32_t)MODEM_UART_RX_PORT
         << _GPIO_EUSART_RXROUTE_PORT_SHIFT)
        |
        ((uint32_t)MODEM_UART_RX_PIN
         << _GPIO_EUSART_RXROUTE_PIN_SHIFT);

    /* Enable UART pin routing */
    GPIO->EUSARTROUTE[MODEM_UART_INDEX].ROUTEEN =
        GPIO_EUSART_ROUTEEN_TXPEN |
        GPIO_EUSART_ROUTEEN_RXPEN;

    /* Clear any pending received data */
    modem_hal_uart_flush_rx();
}

/* =========================================================
 * Power Control
 * ========================================================= */

void modem_hal_set_power(bool enable)
{
    set_control_pin(MODEM_PWR_PORT,
                    MODEM_PWR_PIN,
                    enable,
                    MODEM_PWR_ACTIVE_LEVEL);
}

bool modem_hal_is_power_good(void)
{
    return GPIO_PinInGet(MODEM_PG_PORT,
                         MODEM_PG_PIN)
           == MODEM_PG_ACTIVE_LEVEL;
}

void modem_hal_set_pwrkey(bool asserted)
{
    set_control_pin(MODEM_PWRKEY_PORT,
                    MODEM_PWRKEY_PIN,
                    asserted,
                    MODEM_PWRKEY_ACTIVE_LEVEL);
}

void modem_hal_set_reset(bool asserted)
{
    set_control_pin(MODEM_RST_PORT,
                    MODEM_RST_PIN,
                    asserted,
                    MODEM_RST_ACTIVE_LEVEL);
}

/* =========================================================
 * UART Transmission
 * ========================================================= */

void modem_hal_uart_write_byte(uint8_t data)
{
    EUSART_Tx(MODEM_UART, data);
}

void modem_hal_uart_write(const uint8_t *data,
                          size_t length)
{
    if (data == NULL)
    {
        return;
    }

    for (size_t i = 0; i < length; i++)
    {
        modem_hal_uart_write_byte(data[i]);
    }
}

void modem_hal_uart_write_string(const char *str)
{
    if (str == NULL)
    {
        return;
    }

    while (*str != '\0')
    {
        modem_hal_uart_write_byte((uint8_t)*str);
        str++;
    }
}

/* =========================================================
 * UART Reception
 * ========================================================= */

bool modem_hal_uart_available(void)
{
    return (MODEM_UART->STATUS &
            EUSART_STATUS_RXFL) != 0U;
}

bool modem_hal_uart_read_byte(uint8_t *data,
                             uint32_t timeout_ms)
{
    if (data == NULL)
    {
        return false;
    }

    uint32_t start_time = modem_hal_get_tick_ms();

    do
    {
        /* Check whether a byte has arrived */
        if (modem_hal_uart_available())
        {
            *data = (uint8_t)EUSART_Rx(MODEM_UART);
            return true;
        }

    } while ((uint32_t)(modem_hal_get_tick_ms()
                        - start_time) < timeout_ms);

    /* No byte received before timeout */
    return false;
}

void modem_hal_uart_flush_rx(void)
{
    while (modem_hal_uart_available())
    {
        (void)EUSART_Rx(MODEM_UART);
    }
}

/* =========================================================
 * Timing Functions
 * ========================================================= */

void modem_hal_delay_ms(uint32_t delay_ms)
{
    /* Sleeptimer delay accepts a 16-bit value */
    while (delay_ms > UINT16_MAX)
    {
        sl_sleeptimer_delay_millisecond(UINT16_MAX);
        delay_ms -= UINT16_MAX;
    }

    sl_sleeptimer_delay_millisecond((uint16_t)delay_ms);
}

uint32_t modem_hal_get_tick_ms(void)
{
    return sl_sleeptimer_tick_to_ms(
        sl_sleeptimer_get_tick_count());
}