/* Desk Phone firmware (ECEN 5833 final project)
 *
 * Structure
 *   app.c        start-up order and the scheduler (a table of tasks run round robin, none of them blocks)
 *   config.h     every tunable: timings, credits text, soft key order, modem options
 *   events.c     event queue: tasks post, the UI page on screen consumes
 *   keys.c       TCA8418 keypad -> logical keys (K_0..K_9, K_SOFT1..4, K_SPK, ...), key LEDs
 *   modem.c      SIM7600: power-up, AT command queue, status polling, URC parser, call control
 *   battery.c    V_SENSE on AIN0 -> percent, BQ24074 CHG pin -> charging flag
 *   assets.c     pre-rendered UI pictures: MMC asset pack -> BT815 display memory, at boot
 *   ui.c         page engine and widgets (status bar, soft keys, backgrounds, toast)
 *   page_*.c     one file per screen: boot + credits, home, dial, call
 * Drivers from the bring-up firmware: eve.c (BT815), spi_bus.c, sdspi.c, fpak.c, i2c_bb.c, lp5030.c,
 * tca8418.c, uart_modem.c (now interrupt driven), rtt_min.c, audio.c.
 *
 * Adding a feature usually means: a new page_x.c (+ one line in ui.h), maybe a new event in events.h,
 * maybe a new task in the table below.
 */
#include "em_device.h"
#include "em_cmu.h"
#include "em_gpio.h"
#include "app.h"
#include "config.h"
#include "sys_time.h"
#include "i2c_bb.h"
#include "lp5030.h"
#include "rtt_min.h"
#include "uart_modem.h"
#include "spi_bus.h"
#include "sdspi.h"
#include "fpak.h"
#include "eve.h"
#include "audio.h"
#include "keys.h"
#include "modem.h"
#include "battery.h"
#include "assets.h"
#include "ui.h"
#include "settings.h"
#include "ble.h"
#include "wallpaper.h"

/* ---------------- scheduler ---------------- */
typedef void (*task_fn)(void);
static const task_fn tasks[] = {
  modem_task,        /* AT replies are drained every pass (the UART also has an RX interrupt ring) */
  keys_task,         /* 10 ms keypad poll */
  battery_task,      /* every BATTERY_POLL_MS */
  assets_task,       /* a few MMC sectors per pass until the UI pictures are loaded */
  wallpaper_task,    /* copies the Bluetooth wallpaper into display memory, a few sectors per pass */
  ble_task,          /* file transfer: writes received blocks to the card */
  settings_task,     /* saves changed settings 3 s after the last change */
  ui_task,           /* events -> page, redraw when needed */
};
#define TASK_COUNT (sizeof(tasks) / sizeof(tasks[0]))

/* ---------------- start-up ---------------- */
static void puts_u(uint32_t v) { char b[12]; u32_to_str(b, v); rtt_puts(b); }

static bool lcd_start(void)
{
  rtt_puts("[LCD] starting BT815...\r\n");
  eve_status_t st = eve_init();
  if (st != EVE_OK) {
    rtt_puts(st == EVE_ERR_NO_ID ? "[LCD] BT815 did not answer\r\n"
           : st == EVE_ERR_NO_CPU ? "[LCD] BT815 engines did not start\r\n" : "[LCD] BT815: no video frames\r\n");
    return false;
  }
  rtt_puts(eve_used_crystal() ? "[LCD] BT815 OK (crystal)\r\n" : "[LCD] BT815 OK (internal oscillator)\r\n");
  return true;
}

static bool card_ok;                        /* card answered: settings can be read and saved even without an asset pack */

static bool mmc_start(void)
{
  sd_status_t st = sd_init();
  if (st != SD_OK) { rtt_puts("[MMC] card did not start: "); rtt_puts(sd_err_text(st)); rtt_puts("\r\n"); return false; }
  card_ok = true;
  rtt_puts("[MMC] card OK, "); puts_u(sd_sectors() / 2048u); rtt_puts(" MiB\r\n");
  if (!fpak_open()) { rtt_puts("[MMC] no valid asset pack\r\n"); return false; }
  rtt_puts("[MMC] asset pack: "); puts_u(fpak_count()); rtt_puts(" files\r\n");
  return true;
}

void app_init(void)
{
  CMU_ClockEnable(cmuClock_GPIO, true);
  i2c_bb_init();                          /* also enables the DWT cycle counter used for time */
  sys_time_init();
  audio_init();                           /* PCM_SEL low: modem PCM -> NAU8810 codec */
  spi_bus_init();
  bool led_ok = lp5030_init();
  rtt_init();
  uart_modem_init();

  rtt_puts("\r\n=== Desk Phone firmware ===\r\n");
  if (!led_ok) rtt_puts("[LED] LP5030 did not answer\r\n");
  if (!keys_init()) rtt_puts("[keys] TCA8418 did not answer\r\n");

  bool lcd_ok = lcd_start();
  ui_init(lcd_ok);                        /* boot screen is on the display from here */
  bool pack_ok = lcd_ok && mmc_start();
  settings_load(card_ok);                 /* needs the card; the backlight and clock format come from here */
  assets_start(pack_ok);                  /* pictures stream into display memory while the boot screen shows */
  battery_init();
  ble_init();                             /* file store + Bluetooth settings; the radio starts when the stack boots */
  modem_init();                           /* modem boots in the background (~15 s) */
}

void app_process_action(void)
{
  for (unsigned i = 0; i < TASK_COUNT; i++) tasks[i]();
}
