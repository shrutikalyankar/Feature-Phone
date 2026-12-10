#ifndef BLE_H
#define BLE_H
#include <stdbool.h>
#include <stdint.h>

/* Bluetooth Low Energy: advertises as "Desk Phone XXXX", accepts one connection and runs the file-transfer service
 * (xfer.c) over it so a PC can put contacts, music and other files on the SD card. Needs the Silicon Labs Bluetooth
 * components, see README_BLE.md.  BLE_ENABLE 0 in config.h removes the radio code for builds without the stack. */
typedef enum { BLE_OFF = 0, BLE_ADVERTISING, BLE_CONNECTED } ble_state_t;

void        ble_init(void);                 /* call from app_init(); the stack itself is started by sl_system_init() */
void        ble_task(void);                 /* scheduler: file transfer work */
ble_state_t ble_state(void);
void        ble_set_enabled(bool on);       /* Settings page: stop/start advertising (a connection is closed) */
const char *ble_name(void);                 /* advertised name */
uint16_t    ble_mtu(void);                  /* negotiated ATT MTU (23 until the PC asks for more) */

#endif
