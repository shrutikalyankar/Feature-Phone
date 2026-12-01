// Implements AT commands, calling, SMS and network communication

#include "modem.h"
#include "modem_config.h"
#include "modem_hal_efr32.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* =========================================================
 * Internal Modem State
 * ========================================================= */

static modem_status_t modem_status = MODEM_STATUS_OFF;
static modem_call_status_t call_status = MODEM_CALL_IDLE;

static char rx_buffer[MODEM_RX_BUFFER_SIZE];

static char line_buffer[MODEM_RX_BUFFER_SIZE];
static size_t line_length = 0;
static bool line_overflow = false;

/* =========================================================
 * Internal Helper Functions
 * ========================================================= */

/* Validate a phone number before constructing an AT command */
static bool valid_phone_number(const char *number)
{
    if (number == NULL)
    {
        return false;
    }

    size_t length = strlen(number);

    if (length == 0 || length >= MODEM_PHONE_NUMBER_MAX)
    {
        return false;
    }

    size_t start = (number[0] == '+') ? 1U : 0U;

    if (start == length)
    {
        return false;
    }

    for (size_t i = start; i < length; i++)
    {
        if (number[i] < '0' || number[i] > '9')
        {
            return false;
        }
    }

    return true;
}

/* Handle unsolicited result codes from the modem */
static void handle_notification(const char *line)
{
    if (strcmp(line, "RING") == 0)
    {
        call_status = MODEM_CALL_RINGING;
    }
    else if (strcmp(line, "NO CARRIER") == 0 ||
             strcmp(line, "BUSY") == 0 ||
             strcmp(line, "NO ANSWER") == 0 ||
             strcmp(line, "NO DIALTONE") == 0)
    {
        call_status = MODEM_CALL_IDLE;
    }
    else if (strncmp(line, "+CMTI:", 6) == 0)
    {
        /* TODO: Notify the UI of a new SMS message */
    }
}

/* Assemble incoming UART bytes into complete lines */
static bool receive_line_byte(uint8_t byte)
{
    if (byte == '\r')
    {
        return false;
    }

    if (byte == '\n')
    {
        bool complete = !line_overflow && line_length > 0;

        line_buffer[line_length] = '\0';

        line_length = 0;
        line_overflow = false;

        return complete;
    }

    if (line_length < sizeof(line_buffer) - 1U)
    {
        line_buffer[line_length++] = (char)byte;
    }
    else
    {
        line_overflow = true;
    }

    return false;
}

/* Identify modem error responses */
static bool is_error_response(const char *line)
{
    return strcmp(line, "ERROR") == 0 ||
           strcmp(line, "NO CARRIER") == 0 ||
           strcmp(line, "BUSY") == 0 ||
           strcmp(line, "NO ANSWER") == 0 ||
           strcmp(line, "NO DIALTONE") == 0 ||
           strncmp(line, "+CME ERROR:", 11) == 0 ||
           strncmp(line, "+CMS ERROR:", 11) == 0;
}

/* Wait for an AT command response or SMS prompt */
static bool wait_for_response(char *response,
                              size_t response_size,
                              uint32_t timeout_ms,
                              bool wait_for_prompt)
{
    uint32_t start_time = modem_hal_get_tick_ms();
    size_t position = 0;
    bool overflow = false;
    uint8_t byte;

    if (response != NULL && response_size > 0)
    {
        response[0] = '\0';
    }

    while ((uint32_t)(modem_hal_get_tick_ms() -
                      start_time) < timeout_ms)
    {
        if (!modem_hal_uart_read_byte(&byte, 1U))
        {
            continue;
        }

        /* Store received data in the response buffer */
        if (response != NULL && response_size > 0)
        {
            if (position < response_size - 1U)
            {
                response[position++] = (char)byte;
                response[position] = '\0';
            }
            else
            {
                overflow = true;
            }
        }

        /* SMS commands return a '>' prompt */
        if (wait_for_prompt &&
            byte == '>' &&
            line_length == 0)
        {
            return !overflow;
        }

        /* Process complete response lines */
        if (receive_line_byte(byte))
        {
            handle_notification(line_buffer);

            if (is_error_response(line_buffer))
            {
                return false;
            }

            if (!wait_for_prompt &&
                strcmp(line_buffer, "OK") == 0)
            {
                return !overflow;
            }
        }
    }

    /* Response timeout */
    return false;
}

/* =========================================================
 * AT Command Communication
 * ========================================================= */

bool modem_send_command(const char *command,
                        char *response,
                        size_t response_size,
                        uint32_t timeout_ms)
{
    if (command == NULL ||
        modem_status == MODEM_STATUS_OFF)
    {
        return false;
    }

    /* Process any pending unsolicited notifications */
    modem_process();

    /* Transmit command followed by carriage return */
    modem_hal_uart_write_string(command);
    modem_hal_uart_write_string("\r");

    return wait_for_response(response,
                             response_size,
                             timeout_ms,
                             false);
}

bool modem_check_connection(void)
{
    return modem_send_command("AT",
                              rx_buffer,
                              sizeof(rx_buffer),
                              MODEM_AT_TIMEOUT_MS);
}

/* =========================================================
 * Initialization and Power Control
 * ========================================================= */

bool modem_init(void)
{
    modem_hal_init();

    modem_status = MODEM_STATUS_OFF;
    call_status = MODEM_CALL_IDLE;

    line_length = 0;
    line_overflow = false;

    return true;
}

bool modem_power_on(void)
{
    if (modem_status == MODEM_STATUS_READY)
    {
        return true;
    }

    /* Require recovery before retrying a failed startup */
    if (modem_status != MODEM_STATUS_OFF)
    {
        return false;
    }

    modem_status = MODEM_STATUS_BOOTING;

    /* Release reset and power-key signals */
    modem_hal_set_reset(false);
    modem_hal_set_pwrkey(false);

    /* Enable the modem's 3.8 V regulator */
    modem_hal_set_power(true);

    /* Wait for regulator power-good */
    uint32_t start_time = modem_hal_get_tick_ms();

    while (!modem_hal_is_power_good())
    {
        if ((uint32_t)(modem_hal_get_tick_ms() -
                       start_time) >=
                       MODEM_POWER_GOOD_TIMEOUT_MS)
        {
            modem_hal_set_power(false);
            modem_status = MODEM_STATUS_ERROR;
            return false;
        }

        modem_hal_delay_ms(1U);
    }

    /* Allow the power supply to stabilize */
    modem_hal_delay_ms(MODEM_POWER_STABLE_MS);

    /* Pulse PWRKEY to start the modem */
    modem_hal_set_pwrkey(true);
    modem_hal_delay_ms(MODEM_PWRKEY_PULSE_MS);
    modem_hal_set_pwrkey(false);

    /* Wait for the modem to respond */
    start_time = modem_hal_get_tick_ms();

    while ((uint32_t)(modem_hal_get_tick_ms() -
                      start_time) < MODEM_BOOT_TIMEOUT_MS)
    {
        if (modem_check_connection())
        {
            /* Disable AT command echo */
            if (!modem_send_command("ATE0",
                                    rx_buffer,
                                    sizeof(rx_buffer),
                                    MODEM_AT_TIMEOUT_MS))
            {
                modem_status = MODEM_STATUS_ERROR;
                return false;
            }

            /* Enable detailed modem error messages */
            modem_send_command("AT+CMEE=2",
                               rx_buffer,
                               sizeof(rx_buffer),
                               MODEM_AT_TIMEOUT_MS);

            modem_status = MODEM_STATUS_READY;
            return true;
        }

        modem_hal_delay_ms(500U);
    }

    modem_status = MODEM_STATUS_ERROR;
    return false;
}

bool modem_power_off(void)
{
    if (modem_status == MODEM_STATUS_OFF)
    {
        return true;
    }

    /* Request a graceful modem shutdown */
    if (!modem_send_command("AT+CPOF",
                            rx_buffer,
                            sizeof(rx_buffer),
                            10000U))
    {
        modem_status = MODEM_STATUS_ERROR;
        return false;
    }

    /*
     * Preliminary shutdown delay.
     * Replace with verified shutdown timing or modem
     * STATUS monitoring before hardware deployment.
     */
    modem_hal_delay_ms(10000U);

    modem_hal_set_power(false);

    modem_status = MODEM_STATUS_OFF;
    call_status = MODEM_CALL_IDLE;

    return true;
}

modem_status_t modem_get_status(void)
{
    return modem_status;
}

/* =========================================================
 * SIM and Network Functions
 * ========================================================= */

bool modem_check_sim(void)
{
    if (!modem_send_command("AT+CPIN?",
                            rx_buffer,
                            sizeof(rx_buffer),
                            MODEM_AT_TIMEOUT_MS))
    {
        return false;
    }

    return strstr(rx_buffer, "+CPIN: READY") != NULL;
}

modem_network_status_t modem_get_network_status(void)
{
    int mode;
    int status;

    /* Query LTE/EPS network registration */
    if (!modem_send_command("AT+CEREG?",
                            rx_buffer,
                            sizeof(rx_buffer),
                            MODEM_AT_TIMEOUT_MS))
    {
        return MODEM_NETWORK_UNKNOWN;
    }

    char *result = strstr(rx_buffer, "+CEREG:");

    if (result != NULL &&
        sscanf(result, "+CEREG: %d,%d",
               &mode, &status) == 2)
    {
        if (status >= 0 && status <= 5)
        {
            return (modem_network_status_t)status;
        }
    }

    return MODEM_NETWORK_UNKNOWN;
}

bool modem_check_network(void)
{
    modem_network_status_t status =
        modem_get_network_status();

    return status == MODEM_NETWORK_REGISTERED_HOME ||
           status == MODEM_NETWORK_REGISTERED_ROAMING;
}

bool modem_wait_for_network(uint32_t timeout_ms)
{
    uint32_t start_time = modem_hal_get_tick_ms();

    while ((uint32_t)(modem_hal_get_tick_ms() -
                      start_time) < timeout_ms)
    {
        if (modem_check_network())
        {
            return true;
        }

        modem_hal_delay_ms(1000U);
    }

    return false;
}

int modem_get_signal_strength(void)
{
    int rssi;
    int ber;

    if (!modem_send_command("AT+CSQ",
                            rx_buffer,
                            sizeof(rx_buffer),
                            MODEM_AT_TIMEOUT_MS))
    {
        return -1;
    }

    char *result = strstr(rx_buffer, "+CSQ:");

    if (result != NULL &&
        sscanf(result, "+CSQ: %d,%d",
               &rssi, &ber) == 2)
    {
        if ((rssi >= 0 && rssi <= 31) || rssi == 99)
        {
            return rssi;
        }
    }

    return -1;
}

bool modem_get_operator(char *name, size_t name_size)
{
    if (name == NULL || name_size == 0)
    {
        return false;
    }

    name[0] = '\0';

    /* Select long alphanumeric operator format */
    if (!modem_send_command("AT+COPS=3,0",
                            rx_buffer,
                            sizeof(rx_buffer),
                            MODEM_AT_TIMEOUT_MS))
    {
        return false;
    }

    if (!modem_send_command("AT+COPS?",
                            rx_buffer,
                            sizeof(rx_buffer),
                            MODEM_AT_TIMEOUT_MS))
    {
        return false;
    }

    char *result = strstr(rx_buffer, "+COPS:");

    if (result == NULL)
    {
        return false;
    }

    char *start = strchr(result, '"');

    if (start == NULL)
    {
        return false;
    }

    start++;

    char *end = strchr(start, '"');

    if (end == NULL)
    {
        return false;
    }

    size_t length = (size_t)(end - start);

    if (length >= name_size)
    {
        length = name_size - 1U;
    }

    memcpy(name, start, length);
    name[length] = '\0';

    return true;
}

/* =========================================================
 * Phone Call Functions
 * ========================================================= */

bool modem_dial(const char *number)
{
    char command[MODEM_TX_BUFFER_SIZE];

    if (modem_status != MODEM_STATUS_READY ||
        call_status != MODEM_CALL_IDLE ||
        !valid_phone_number(number))
    {
        return false;
    }

    /* Semicolon indicates a voice call */
    snprintf(command,
             sizeof(command),
             "ATD%s;",
             number);

    call_status = MODEM_CALL_DIALING;

    if (!modem_send_command(command,
                            rx_buffer,
                            sizeof(rx_buffer),
                            MODEM_CALL_TIMEOUT_MS))
    {
        call_status = MODEM_CALL_IDLE;
        return false;
    }

    return true;
}

bool modem_answer(void)
{
    if (modem_status != MODEM_STATUS_READY)
    {
        return false;
    }

    if (!modem_send_command("ATA",
                            rx_buffer,
                            sizeof(rx_buffer),
                            MODEM_CALL_TIMEOUT_MS))
    {
        return false;
    }

    call_status = MODEM_CALL_ACTIVE;

    return true;
}

bool modem_hangup(void)
{
    if (!modem_send_command("ATH",
                            rx_buffer,
                            sizeof(rx_buffer),
                            MODEM_CALL_TIMEOUT_MS))
    {
        return false;
    }

    call_status = MODEM_CALL_IDLE;

    return true;
}

modem_call_status_t modem_get_call_status(void)
{
    int index;
    int direction;
    int status;

    if (modem_status != MODEM_STATUS_READY)
    {
        return call_status;
    }

    /* Query current calls */
    if (modem_send_command("AT+CLCC",
                           rx_buffer,
                           sizeof(rx_buffer),
                           MODEM_AT_TIMEOUT_MS))
    {
        char *result = strstr(rx_buffer, "+CLCC:");

        if (result == NULL)
        {
            call_status = MODEM_CALL_IDLE;
        }
        else if (sscanf(result,
                        "+CLCC: %d,%d,%d",
                        &index,
                        &direction,
                        &status) == 3)
        {
            switch (status)
            {
                case 0:
                case 1:
                    call_status = MODEM_CALL_ACTIVE;
                    break;

                case 2:
                case 3:
                    call_status = MODEM_CALL_DIALING;
                    break;

                case 4:
                case 5:
                    call_status = MODEM_CALL_RINGING;
                    break;

                default:
                    break;
            }
        }
    }

    return call_status;
}

/* =========================================================
 * SMS Functions
 * ========================================================= */

bool modem_sms_init(void)
{
    /* Enable SMS text mode */
    if (!modem_send_command("AT+CMGF=1",
                            rx_buffer,
                            sizeof(rx_buffer),
                            MODEM_AT_TIMEOUT_MS))
    {
        return false;
    }

    /* Configure incoming SMS storage notifications */
    return modem_send_command("AT+CNMI=2,1,0,0,0",
                              rx_buffer,
                              sizeof(rx_buffer),
                              MODEM_AT_TIMEOUT_MS);
}

bool modem_send_sms(const char *number,
                    const char *message)
{
    char command[MODEM_TX_BUFFER_SIZE];

    if (modem_status != MODEM_STATUS_READY ||
        !valid_phone_number(number) ||
        message == NULL)
    {
        return false;
    }

    size_t length = strlen(message);

    if (length == 0 ||
        length > MODEM_SMS_MAX_LENGTH)
    {
        return false;
    }

    /* Reject characters that could terminate SMS entry */
    for (size_t i = 0; i < length; i++)
    {
        if ((uint8_t)message[i] == 0x1A ||
            (uint8_t)message[i] == 0x1B)
        {
            return false;
        }
    }

    if (!modem_sms_init())
    {
        return false;
    }

    /* Specify the destination phone number */
    snprintf(command,
             sizeof(command),
             "AT+CMGS=\"%s\"\r",
             number);

    modem_process();
    modem_hal_uart_write_string(command);

    /* Wait for the modem's SMS input prompt */
    if (!wait_for_response(rx_buffer,
                           sizeof(rx_buffer),
                           MODEM_AT_TIMEOUT_MS,
                           true))
    {
        /* ESC cancels SMS input if the modem entered it */
        modem_hal_uart_write_byte(0x1B);
        return false;
    }

    /* Send the actual message */
    modem_hal_uart_write_string(message);

    /* Ctrl+Z submits the SMS */
    modem_hal_uart_write_byte(0x1A);

    /* Wait for message submission confirmation */
    if (!wait_for_response(rx_buffer,
                           sizeof(rx_buffer),
                           MODEM_SMS_TIMEOUT_MS,
                           false))
    {
        return false;
    }

    return strstr(rx_buffer, "+CMGS:") != NULL;
}

bool modem_read_sms(uint16_t index,
                    char *response,
                    size_t response_size)
{
    char command[32];

    if (response == NULL || response_size == 0)
    {
        return false;
    }

    snprintf(command,
             sizeof(command),
             "AT+CMGR=%u",
             (unsigned int)index);

    return modem_send_command(command,
                              response,
                              response_size,
                              MODEM_AT_TIMEOUT_MS);
}

bool modem_delete_sms(uint16_t index)
{
    char command[32];

    snprintf(command,
             sizeof(command),
             "AT+CMGD=%u",
             (unsigned int)index);

    return modem_send_command(command,
                              rx_buffer,
                              sizeof(rx_buffer),
                              MODEM_AT_TIMEOUT_MS);
}

/* =========================================================
 * Background Processing
 * ========================================================= */

void modem_process(void)
{
    uint8_t byte;

    /* Process pending data without blocking indefinitely */
    for (size_t i = 0; i < MODEM_RX_BUFFER_SIZE; i++)
    {
        if (!modem_hal_uart_read_byte(&byte, 0U))
        {
            break;
        }

        if (receive_line_byte(byte))
        {
            handle_notification(line_buffer);
        }
    }
}