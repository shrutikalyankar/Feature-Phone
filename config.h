#ifndef CONFIG_H
#define CONFIG_H
/* Every tunable of the phone firmware in one place. Change values here, rebuild, flash. */

/* ---------------- boot / credits ---------------- */
#define UI_BOOT_MIN_MS        1500u    /* "System Booting..." stays at least this long */
#define UI_BOOT_MAX_MS        8000u    /* ...and at most this long, even if the MMC assets are still loading */
#define UI_CREDITS_MS         5000u    /* credits screen; any key skips it */

#define CREDIT_COURSE         "ECEN 5833"
#define CREDIT_COURSE_NAME    "Low Power Embedded Design Techniques"
#define CREDIT_PROJECT        "Final Project"
#define CREDIT_TITLE          "Cellular Desk Phone with Solar"
#define CREDIT_NAME_1         "Pranav Shastry"
#define CREDIT_NAME_2         "Shruti Kalyankar"
#define CREDIT_NAME_3         "Hafsa Shaukat"

/* ---------------- display ---------------- */
#define BL_LEVEL              100u     /* backlight duty 0..128 */
#define BL_DELAY_MS           150u     /* video must run >= 100 ms before the backlight (panel datasheet) */
#define UI_USE_ROMFONT        1        /* 1 = big ROM fonts 32..34 for the clock and dialled number, 0 = font 31 only */
#define UI_TOAST_MS           1600u
#define UI_CALL_END_SHOW_MS   2500u    /* "Call ended" screen before going home */
#define CLOCK_24H             0        /* 0 = 12-hour clock with AM/PM */

/* ---------------- dialer ---------------- */
#define DIAL_MAX_DIGITS       24
#define DIAL_DEFAULT_SPEAKER  1        /* Call soft key / MENU OK: 1 = speaker phone, 0 = handset (SPEAKER key is always speaker) */

/* ---------------- modem ---------------- */
#define MODEM_BOOT_WAIT_MS    12000u   /* after PWRKEY, before the first "AT" (or sooner if "RDY" arrives) */
#define MODEM_POLL_MS         1000u    /* one status query per period, round robin (SIM, signal, network, operator, clock) */
#define MODEM_LOG_POLLS       0        /* 1 = also print the periodic status queries in the RTT terminal */
#define MODEM_VOLUME_DEFAULT  4        /* AT+CLVL level 0..5 */
/* Mic mux U16 SEL (HS_BS_MIC_SELECTOR) is the modem's GPIO6, module pin 34: low = handset mic, high = base mic.
 * The GPIO number the AT commands want is NOT verified for this module: type AT+CGDRT=? in RTT to see the list. */
#define MIC_SEL_ENABLE        1
#define MIC_SEL_GPIO_ID       6

/* ---------------- battery ---------------- */
/* V_SENSE = VBAT through R118/R119 (1M/1M) on the MCU's AIN0 pad (pin 26). Needs the "IADC" software component
 * in the Studio project. Set to 0 if you cannot add it: the battery then shows "--%". */
#ifndef BATTERY_USE_IADC
#define BATTERY_USE_IADC      1
#endif
#define BATTERY_DIVIDER_X1000 2000u    /* VBAT = V_SENSE * 2.000 */
#define BATTERY_POLL_MS       2000u
#define BATTERY_LOW_PERCENT   15

/* ---------------- keys ---------------- */
/* The four soft keys on the right of the screen, top to bottom. Swap these if your buttons are in another order. */
#define SOFTKEY_1_TCA         42u      /* CONTROL_C1 */
#define SOFTKEY_2_TCA         43u      /* CONTROL_C2 */
#define SOFTKEY_3_TCA         44u      /* CONTROL_C3 */
#define SOFTKEY_4_TCA         45u      /* CONTROL_C4 */
#define KEY_LED_LEVEL         0xC0u

/* Bluetooth file transfer (ble.c). 0 = leave the radio code out (use this until the Bluetooth components are added, README_BLE.md) */
#define BLE_ENABLE            1

#endif
