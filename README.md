# Cellular Desk Phone with Solar

**Team EM4** · ECEN 5833 Low Power Embedded Design Techniques · CU Boulder · Fall 2026
Shruti Kalyankar · Pranav Shastry · Hafsa Shaukat

A desk phone for places with no landline: a cellular (LTE) modem, a keypad and a 5" colour display, powered from a battery that is
charged by a solar panel, built around a Silicon Labs EFR32BG24 (Cortex-M33) low-power wireless MCU.

## Video

**Demo video:** [Watch the demo here](https://drive.google.com/file/d/1mFVxdIcLJdBvcud3H8-IUFp4rqTaVwJa/view?usp=drive_link)

What the video shows: 
- [ ] Keypad and display: dial screen, call screen, messages, settings
- [ ] Cellular call / SMS through the SIM7600 modem
- [ ] Bluetooth LE transfer of contacts and wallpaper from a smartphone
- [ ] Solar charging and measured power numbers

## Final product

<p align="center">
  <img src="images/Final_Product.jpg" width="700" alt="Assembled Cellular Desk Phone with Solar prototype">
</p>

*The assembled desk phone: 5" display, keypad, LTE modem and solar-charged battery.*

## Why this phone (unique features)

| | Feature | Detail |
|---|---|---|
| 1 | **Solar-charged** | Battery charger (BQ24074) with a solar input; battery voltage and charging state are read by the MCU and shown in the status bar. |
| 2 | **Cellular voice and SMS with no smartphone** | SIM7600NA-H LTE modem driven by an AT-command queue with a URC parser; calls, texts, signal bars, network time. |
| 3 | **Low-power MCU architecture** | EFR32BG24 (ARM Cortex-M33, 1536 KB flash). Non-blocking round-robin scheduler; the UI is a display list on the BT815, so no frame buffer is kept in MCU RAM. |
| 4 | **Rich display, tiny RAM cost** | BT815 graphics controller + 5" 800x480 LCD; UI pictures are pre-rendered and stored on the SD NAND, copied once into the BT815's own memory. |
| 5 | **Wireless content loading over Bluetooth LE** | Custom GATT file-transfer service: a smartphone web app (Android Chrome / iPhone Bluefy) or a PC tool sends contacts and a wallpaper to the phone. CRC-32 checked, power-fail safe. |
| 6 | **Contacts with names** | `contacts.csv` from the smartphone's address book; names shown on call and message screens. |
| 7 | **Persistent settings** | Brightness, volume, speaker/handset, 12/24 h clock, key lights, Bluetooth on/off, saved on the SD NAND. |
| 8 | **Soldered storage that is still updatable** | In-system SD NAND programming over SWD, and over-the-air file transfer over BLE. |

## Hardware block diagram

```mermaid
flowchart LR
  SOL["Solar panel"] --> CHG["BQ24074<br/>battery charger"]
  USB["USB / DC input"] -.-> CHG
  CHG --> BAT["Li-ion battery"]
  BAT --> REG["Voltage regulators"]
  CHG -- "CHG status" --> MCU
  BAT -- "V_SENSE divider" --> MCU

  subgraph CORE["Processing and radio"]
    MCU["EFR32BG24B110F1536IM48<br/>Cortex-M33 + BLE 5 radio"]
    ANT["2.4 GHz antenna<br/>(RF2G4_IO)"]
    MCU --- ANT
  end

  MCU -- "UART + level shifter" --> MODEM["SIM7600NA-H<br/>LTE modem + SIM"]
  MCU -- "I2C" --> KEY["TCA8418<br/>keypad controller"]
  KEY --- KEYS["Keypad, soft keys,<br/>arrow keys"]
  MCU -- "I2C" --> LED["LP5030<br/>LED driver (key lights)"]
  MCU -- "SPI (EUSART1)" --> BT815["BT815 graphics"]
  BT815 --> LCD["5 in 800x480 LCD<br/>+ PWM backlight"]
  MCU -- "SPI (EUSART1)" --> SD["MK SD NAND<br/>(assets, settings, files)"]
  MCU -- "PCM select" --> MUX["TMUX1574<br/>audio mux"]
  MODEM -- "PCM + I2C control" --> CODEC["NAU8810<br/>audio codec"]
  MUX --- CODEC
  CODEC --> SPK["Speaker, handset, microphone"]
  MCU -- "SWD + RTT" --> DBG["J-Link debug header"]

  REG --> MCU
  REG --> MODEM
  REG --> BT815
```

## PCB

| <img src="images/PCB.jpg" width="400" alt="PCB with most parts soldered"> | <img src="images/PCB_LCD" width="400" alt="PCB with the LCD connected"> |

*Custom 2-layer board with the EFR32BG24 MCU, SIM7600 modem, BT815 display controller, SD NAND and charger.*

Key interfaces

| Link | Bus | Notes |
|---|---|---|
| MCU ↔ BT815 and SD NAND | SPI, hardware EUSART1 | Shared bus, separate chip-select GPIOs (PC07 BT815, PC08 SD); BT815 power-down line held low while the SD loaders run |
| MCU ↔ modem | UART (interrupt driven) | Through a level shifter; AT commands, URCs |
| MCU ↔ keypad, LEDs | I2C | TCA8418, LP5030 |
| Modem ↔ audio codec | PCM + I2C | Codec registers are written with `AT+CWIIC` |
| Battery sense | IADC (AIN0) | Divider on V_SENSE |
| Debug / programming | SWD + SEGGER RTT | RTT log; SD NAND loader streams over SWD |

## Software block diagram

```mermaid
flowchart TB
  subgraph APP["Application (app.c: round-robin scheduler, nothing blocks)"]
    direction TB
    UI["ui.c page engine<br/>home, dial, call, messages,<br/>compose, contacts, settings, about"]
    EVT["events.c<br/>event queue"]
    MOD["modem.c<br/>AT queue, URC parser,<br/>call and SMS control"]
    KEYS["keys.c<br/>keypad to logical keys"]
    BATT["battery.c<br/>IADC to percent, charging"]
    SET["settings.c<br/>persistent settings"]
    CON["contacts.c<br/>contacts.csv parser"]
    WALL["wallpaper.c<br/>Home background"]
    AST["assets.c<br/>UI pictures to BT815 memory"]
  end

  subgraph BLE["Bluetooth LE file transfer"]
    BLEC["ble.c<br/>Silicon Labs stack glue,<br/>GATT service"]
    XFER["xfer.c<br/>protocol: PUT / LIST / DELETE,<br/>CRC-32"]
    UFS["userfs.c<br/>file store on SD NAND"]
  end

  subgraph DRV["Drivers"]
    EVE["eve.c BT815"]
    SDSPI["sdspi.c + fpak.c<br/>SD NAND, asset pack"]
    UART["uart_modem.c"]
    I2C["i2c_bb.c, tca8418.c, lp5030.c"]
    AUD["audio.c<br/>NAU8810 via modem I2C"]
  end

  MOD --> EVT
  KEYS --> EVT
  BATT --> EVT
  BLEC --> XFER --> UFS --> SDSPI
  EVT --> UI
  UI --> EVE
  UI --> CON
  UI --> WALL
  CON --> UFS
  WALL --> UFS
  WALL --> EVE
  AST --> SDSPI
  AST --> EVE
  SET --> SDSPI
  MOD --> UART
  MOD --> AUD
  KEYS --> I2C
  XFER -. "changes" .-> CON
  XFER -. "changes" .-> WALL
```

### How data moves (one example: contacts from a smartphone)
1. Smartphone web app picks contacts from the address book and builds `contacts.csv`.
2. It connects over BLE, writes a PUT command, then the file in blocks; the phone acknowledges each block.
3. `xfer.c` writes the blocks to the SD NAND and checks the CRC-32 before `userfs.c` makes the file visible.
4. `contacts.c` reloads the list; the call and message screens now show names instead of numbers.

## Storage layout (SD NAND, raw 512-byte sectors)

| LBA | Contents |
|---|---|
| 2040 | Settings record (`PSET`, CRC-32) |
| 2048 | UI asset pack (`FPAK`, pre-rendered pictures) |
| 65536 | File store written over Bluetooth (`UFS1`: contacts.csv, wallpaper.img, ...) |

## Bluetooth transfer protocol (summary)
Service `6f1c0001-5a3e-4b7d-9c21-d3a7e5b80a10`: Control (write), Data (write without response), Status (notify).
Commands: PUT, LIST, DELETE, INFO, ABORT, FORMAT. Full description in `xfer.h`.

## Build and flash
1. Simplicity Studio 5, GSDK 4.3.2, project for EFR32BG24B110F1536IM48.
2. Software components: Bluetooth Core with Connection, GATT Server, Legacy Advertising and System, plus Static GATT Database;
   apply `gatt_configuration.btconf`; IADC; Power Manager. Sleep clock: precision LFRCO, 500 ppm (no 32 kHz crystal on the board).
3. Build, flash over J-Link, open the RTT viewer for the log (`[ble] advertising as Desk Phone XXXX`).
4. Load the PC tools: `pip install bleak`, then `python tools/ble_upload.py scan | format | put contacts.csv | list`.
5. Smartphone web app: hosted on GitHub Pages at https://shrutikalyankar.github.io/deskphone/ (open in Chrome on Android or Bluefy on iPhone to send contacts and wallpapers to the phone over Bluetooth).

<!-- ## Measured results
*(fill in with your measurements: always give units and test conditions)*

| Measurement | Result | Conditions |
|---|---|---|
| Sleep / idle current | _TBD_ | _supply voltage, modem state, display state_ |
| Active current (call, display on) | _TBD_ | |
| Solar charge current / voltage | _TBD_ | _light source, distance, panel_ |
| Estimated runtime on battery | _TBD_ | _battery capacity, usage assumptions_ | -->

## Repository contents

- `firmware/feature_phone/` firmware sources: `src/` (app, drivers, modem, ble, ui, bringup), `include/` and `config/btconf/`
- `firmware/legacy/` earlier bring-up code from the first weeks
- `tools/` PC Bluetooth upload tool and wallpaper converter
- `phone_app/index.html` smartphone web app for sending contacts and wallpapers
- `hardware/` schematic and PCB files
- `docs/` reports and diagrams
- `tests/` PC tests

## Known limits
- The Bluetooth link has no pairing or encryption; turn Bluetooth off in Settings when not transferring.
- The smartphone web app is tested against the real firmware code on a PC and in a desktop browser; Android and iPhone browser support depends on Chrome / Bluefy.
