// Declares the public modem functions used by the phone application

#ifndef MODEM_H
#define MODEM_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/* =========================================================
 * Modem Status
 * ========================================================= */

typedef enum
{
    MODEM_STATUS_OFF,
    MODEM_STATUS_BOOTING,
    MODEM_STATUS_READY,
    MODEM_STATUS_ERROR

} modem_status_t;

/* =========================================================
 * Network Registration Status
 * ========================================================= */

typedef enum
{
    MODEM_NETWORK_NOT_REGISTERED = 0,
    MODEM_NETWORK_REGISTERED_HOME = 1,
    MODEM_NETWORK_SEARCHING = 2,
    MODEM_NETWORK_DENIED = 3,
    MODEM_NETWORK_UNKNOWN = 4,
    MODEM_NETWORK_REGISTERED_ROAMING = 5

} modem_network_status_t;

/* =========================================================
 * Phone Call Status
 * ========================================================= */

typedef enum
{
    MODEM_CALL_IDLE,
    MODEM_CALL_DIALING,
    MODEM_CALL_RINGING,
    MODEM_CALL_ACTIVE

} modem_call_status_t;

/* =========================================================
 * Initialization and Power Control
 * ========================================================= */

/* Initialize the modem driver */
bool modem_init(void);

/* Turn on the modem */
bool modem_power_on(void);

/* Gracefully shut down the modem */
bool modem_power_off(void);

/* Return the current modem status */
modem_status_t modem_get_status(void);

/* =========================================================
 * AT Command Communication
 * ========================================================= */

/* Check whether the modem responds to AT commands */
bool modem_check_connection(void);

/* Send an AT command and receive its response */
bool modem_send_command(const char *command,
                        char *response,
                        size_t response_size,
                        uint32_t timeout_ms);

/* =========================================================
 * SIM and Network Functions
 * ========================================================= */

/* Check whether the SIM card is ready */
bool modem_check_sim(void);

/* Get the current network registration status */
modem_network_status_t modem_get_network_status(void);

/* Wait for cellular network registration */
bool modem_wait_for_network(uint32_t timeout_ms);

/* Check whether the modem is registered */
bool modem_check_network(void);

/* Get raw signal strength (0-31, 99 unknown,
 * or -1 on command failure) */
int modem_get_signal_strength(void);

/* Get the cellular network operator name */
bool modem_get_operator(char *name,
                        size_t name_size);

/* =========================================================
 * Phone Call Functions
 * ========================================================= */

/* Dial a phone number */
bool modem_dial(const char *number);

/* Answer an incoming phone call */
bool modem_answer(void);

/* Hang up the current phone call */
bool modem_hangup(void);

/* Return the last known call status */
modem_call_status_t modem_get_call_status(void);

/* =========================================================
 * SMS Functions
 * ========================================================= */

/* Configure the modem for SMS text mode */
bool modem_sms_init(void);

/* Send an SMS message */
bool modem_send_sms(const char *number,
                    const char *message);

/* Read an SMS message from modem storage */
bool modem_read_sms(uint16_t index,
                    char *response,
                    size_t response_size);

/* Delete an SMS message from modem storage */
bool modem_delete_sms(uint16_t index);

/* =========================================================
 * Background Processing
 * ========================================================= */

/* Process incoming modem notifications */
void modem_process(void);

#endif /* MODEM_H */