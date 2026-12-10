#include <string.h>
#include "settings.h"
#include "config.h"
#include "sdspi.h"
#include "fpak.h"
#include "rtt_min.h"
#include "sys_time.h"

#define SAVE_DELAY_MS 3000u

static settings_t s = { BL_LEVEL, MODEM_VOLUME_DEFAULT, DIAL_DEFAULT_SPEAKER, CLOCK_24H, 3u, 1u };   /* same as load_defaults(), valid before settings_load() runs */
static bool       s_card;
static bool       s_dirty;
static uint32_t   s_t0;

static void load_defaults(void)
{
  s.brightness = (uint8_t)((BL_LEVEL < BRIGHTNESS_MIN) ? BRIGHTNESS_MIN : (BL_LEVEL > BRIGHTNESS_MAX) ? BRIGHTNESS_MAX : BL_LEVEL);
  s.volume     = MODEM_VOLUME_DEFAULT;
  s.speaker    = DIAL_DEFAULT_SPEAKER ? 1u : 0u;
  s.clock24    = CLOCK_24H ? 1u : 0u;
  s.key_led    = 3u;
  s.ble_on     = 1u;
}

static bool valid(const settings_t *v)
{
  return v->brightness >= BRIGHTNESS_MIN && v->brightness <= BRIGHTNESS_MAX && v->volume <= VOLUME_MAX
      && v->speaker <= 1u && v->clock24 <= 1u && v->key_led < KEY_LED_LEVELS && v->ble_on <= 1u;
}

/* record: "PSET", version 2 (1 = no BLE byte), 6 setting bytes, 2 reserved, CRC-32 of bytes 0..11 */
void settings_load(bool card_ok)
{
  s_card = card_ok;
  s_dirty = false;
  load_defaults();
  if (!card_ok) { rtt_puts("[settings] no card: defaults, changes will not be kept\r\n"); return; }
  uint8_t b[512];
  if (sd_read(SETTINGS_LBA, b) != SD_OK) { rtt_puts("[settings] could not read the card: defaults\r\n"); return; }
  if (memcmp(b, "PSET", 4) != 0 || b[4] > 2u || b[4] < 1u) { rtt_puts("[settings] none saved yet: defaults\r\n"); return; }
  uint32_t crc = (uint32_t)b[12] | ((uint32_t)b[13] << 8) | ((uint32_t)b[14] << 16) | ((uint32_t)b[15] << 24);
  if (fpak_crc32(0, b, 12) != crc) { rtt_puts("[settings] saved record damaged: defaults\r\n"); return; }
  settings_t v = { b[5], b[6], b[7], b[8], b[9], (b[4] >= 2u) ? b[10] : 1u };   /* version 1 records have no BLE byte */
  if (!valid(&v)) { rtt_puts("[settings] saved values out of range: defaults\r\n"); return; }
  s = v;
  rtt_puts("[settings] loaded\r\n");
}

const settings_t *settings(void) { return &s; }
settings_t *settings_edit(void) { return &s; }

void settings_changed(void)
{
  if (!valid(&s)) load_defaults();
  s_dirty = true;
  s_t0 = sys_ms();
}

void settings_defaults(void)
{
  load_defaults();
  settings_changed();
}

void settings_save_now(void)
{
  if (!s_dirty) return;
  s_dirty = false;
  if (!s_card) return;
  uint8_t b[512];
  memset(b, 0, sizeof(b));
  memcpy(b, "PSET", 4);
  b[4] = 2; b[10] = s.ble_on; b[5] = s.brightness; b[6] = s.volume; b[7] = s.speaker; b[8] = s.clock24; b[9] = s.key_led;
  uint32_t crc = fpak_crc32(0, b, 12);
  b[12] = (uint8_t)crc; b[13] = (uint8_t)(crc >> 8); b[14] = (uint8_t)(crc >> 16); b[15] = (uint8_t)(crc >> 24);
  sd_status_t r = sd_write(SETTINGS_LBA, b);
  rtt_puts(r == SD_OK ? "[settings] saved\r\n" : "[settings] SAVE FAILED: ");
  if (r != SD_OK) { rtt_puts(sd_err_text(r)); rtt_puts("\r\n"); }
}

void settings_task(void)
{
  if (s_dirty && (sys_ms() - s_t0) >= SAVE_DELAY_MS) settings_save_now();
}

uint8_t settings_key_led_value(void)
{
  static const uint8_t lv[KEY_LED_LEVELS] = { 0x00u, 0x30u, 0x80u, 0xC0u };
  return lv[s.key_led < KEY_LED_LEVELS ? s.key_led : KEY_LED_LEVELS - 1u];
}
