/* Bluetooth glue between the Silicon Labs stack and xfer.c.
 *
 * The stack calls sl_bt_on_event() from sl_system_process_action() in the main loop, so every handler here runs in
 * the same context as the rest of the firmware (no locking needed), but a handler must not block for long.
 * Writing to the card happens in ble_task(), never inside an event handler. */
#include <stdio.h>
#include <string.h>
#include "config.h"
#include "ble.h"
#include "xfer.h"
#include "contacts.h"
#include "wallpaper.h"
#include "settings.h"
#include "rtt_min.h"
#include "sys_time.h"
#include "events.h"

#if BLE_ENABLE
#include "sl_bluetooth.h"
#include "gatt_db.h"

/* no Application Assert component needed: report the error code on RTT and carry on */
static void bt_check(sl_status_t sc, int line)
{
  if (sc == SL_STATUS_OK) return;
  char b[48] = "[ble] error 0x";
  static const char hx[] = "0123456789ABCDEF";
  size_t n = strlen(b);
  for (int i = 28; i >= 0; i -= 4) b[n++] = hx[(sc >> i) & 0xFu];
  b[n] = 0;
  rtt_puts(b); rtt_puts(" at ble.c line "); { char l[8]; int k = 0, v = line; char t[8]; do { t[k++] = (char)('0' + v % 10); v /= 10; } while (v); for (int i = 0; i < k; i++) l[i] = t[k - 1 - i]; l[k] = 0; rtt_puts(l); } rtt_puts("\r\n");
}
#define app_assert_status(sc) bt_check((sc), __LINE__)

static uint8_t     adv_set = 0xFFu;
static uint8_t     conn = 0xFFu;
static bool        want_on = true;
static bool        booted;
static bool        notify_on;
static uint16_t    mtu = 23u;
static char        dev_name[20] = "Desk Phone";
static ble_state_t state = BLE_OFF;

uint32_t xfer_now_ms(void) { return sys_ms(); }

void xfer_notify(const uint8_t *d, uint8_t n)
{
  if (conn == 0xFFu || !notify_on) return;
  if (n > mtu - 3u) n = (uint8_t)(mtu - 3u);
  sl_status_t sc = sl_bt_gatt_server_send_notification(conn, gattdb_xfer_status, n, d);
  if (sc != SL_STATUS_OK) { rtt_puts("[ble] notification failed\r\n"); }
}

static void start_advertising(void)
{
  if (!booted || !want_on || conn != 0xFFu) return;
  sl_status_t sc = sl_bt_legacy_advertiser_generate_data(adv_set, sl_bt_advertiser_general_discoverable);
  app_assert_status(sc);
  sc = sl_bt_legacy_advertiser_start(adv_set, sl_bt_advertiser_connectable_scannable);
  app_assert_status(sc);
  state = BLE_ADVERTISING;
  rtt_puts("[ble] advertising as "); rtt_puts(dev_name); rtt_puts("\r\n");
}

void ble_init(void)
{
  want_on = settings()->ble_on != 0u;
  xfer_init();
  (void)contacts_load();                   /* names for the call and message screens */
  wallpaper_reload();
}

ble_state_t ble_state(void)   { return state; }
const char *ble_name(void)    { return dev_name; }
uint16_t    ble_mtu(void)     { return mtu; }

void ble_set_enabled(bool on)
{
  want_on = on;
  if (!booted) return;
  if (!on) {
    if (conn != 0xFFu) sl_bt_connection_close(conn);
    else { sl_bt_advertiser_stop(adv_set); state = BLE_OFF; rtt_puts("[ble] off\r\n"); }
  } else if (conn == 0xFFu && state == BLE_OFF) {
    start_advertising();
  }
}

static uint32_t seen_files;
void ble_task(void)
{
  xfer_task();
  if (xfer_changes() != seen_files) { seen_files = xfer_changes(); (void)contacts_load(); wallpaper_reload(); }   /* an upload, delete or format may have changed contacts.csv or the wallpaper */
}

void sl_bt_on_event(sl_bt_msg_t *evt)
{
  sl_status_t sc;
  switch (SL_BT_MSG_ID(evt->header)) {
    case sl_bt_evt_system_boot_id: {
      bd_addr addr; uint8_t type;
      sc = sl_bt_system_get_identity_address(&addr, &type);
      app_assert_status(sc);
      snprintf(dev_name, sizeof(dev_name), "Desk Phone %02X%02X", addr.addr[1], addr.addr[0]);
      sc = sl_bt_gatt_server_write_attribute_value(gattdb_device_name, 0, (uint8_t)strlen(dev_name), (const uint8_t *)dev_name);
      app_assert_status(sc);
      uint16_t mtu_out;
      sc = sl_bt_gatt_server_set_max_mtu(247, &mtu_out);
      app_assert_status(sc);
      sc = sl_bt_advertiser_create_set(&adv_set);
      app_assert_status(sc);
      sc = sl_bt_advertiser_set_timing(adv_set, 160, 160, 0, 0);          /* 100 ms */
      app_assert_status(sc);
      booted = true;
      rtt_puts("[ble] stack started\r\n");
      if (want_on) start_advertising(); else { state = BLE_OFF; rtt_puts("[ble] off (Settings)\r\n"); }
      break;
    }
    case sl_bt_evt_connection_opened_id:
      conn = evt->data.evt_connection_opened.connection;
      mtu = 23u; notify_on = false;
      state = BLE_CONNECTED;
      rtt_puts("[ble] connected\r\n");
      /* fast connection (7.5 - 15 ms) and 2M PHY for file transfers; the PC may refuse either */
      (void)sl_bt_connection_set_parameters(conn, 6, 12, 0, 300, 0, 0xFFFF);
      (void)sl_bt_connection_set_preferred_phy(conn, 0x02, 0xFF);
      ev_post(EV_BLE, 0, BLE_CONNECTED);
      break;
    case sl_bt_evt_gatt_mtu_exchanged_id:
      mtu = evt->data.evt_gatt_mtu_exchanged.mtu;
      break;
    case sl_bt_evt_connection_closed_id:
      conn = 0xFFu; notify_on = false; mtu = 23u;
      xfer_on_disconnect();
      rtt_puts("[ble] disconnected\r\n");
      state = BLE_OFF;
      ev_post(EV_BLE, 0, BLE_OFF);
      start_advertising();
      break;
    case sl_bt_evt_gatt_server_characteristic_status_id: {
      const sl_bt_evt_gatt_server_characteristic_status_t *s = &evt->data.evt_gatt_server_characteristic_status;
      if (s->characteristic == gattdb_xfer_status && s->status_flags == sl_bt_gatt_server_client_config)
        notify_on = (s->client_config_flags & sl_bt_gatt_server_notification) != 0;
      break;
    }
    case sl_bt_evt_gatt_server_attribute_value_id: {
      const sl_bt_evt_gatt_server_attribute_value_t *w = &evt->data.evt_gatt_server_attribute_value;
      if (w->attribute == gattdb_xfer_data)      xfer_on_data(w->value.data, w->value.len);
      else if (w->attribute == gattdb_xfer_ctrl) xfer_on_ctrl(w->value.data, w->value.len);
      break;
    }
    default:
      break;
  }
}

#else  /* BLE_ENABLE 0: no radio, the rest of the firmware does not notice */
uint32_t    xfer_now_ms(void) { return sys_ms(); }
void        xfer_notify(const uint8_t *d, uint8_t n) { (void)d; (void)n; }
void        ble_init(void) { xfer_init(); (void)contacts_load(); wallpaper_reload(); }
void        ble_task(void) { }
ble_state_t ble_state(void) { return BLE_OFF; }
void        ble_set_enabled(bool on) { (void)on; }
const char *ble_name(void) { return ""; }
uint16_t    ble_mtu(void) { return 0; }
#endif
