# Wire and flash the phone

[Pinout](../README.md#pinout) &middot; [First flash](#first-flash) &middot; [Install packages](packages.md)

## Board selection

Choose an ESP32-S3 development board with 16 MiB QIO flash, 8 MiB OPI PSRAM and the GPIOs in the [pinout](../README.md#pinout). Pair it with a classic 4 MiB ESP32-WROOM board with GPIO16 and GPIO17 available.

- Check the schematic for shared pins. The [DevKitC-1 v1.1](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s3/esp32-s3-devkitc-1/user_guide_v1.1.html) RGB LED shares GPIO38 with SD CMD. Prefer a board with the LED on GPIO48. Leave GPIO41 reserved.
- The prototype used an S3-CAM. If your board has a socket or camera, check its routing before skipping the corresponding wiring. The external build has not been bench-tested.

## Power and display

Power each development board through its own USB-to-UART port or use a suitable supply for its rated input. Join all grounds. Keep independent supply outputs separate. Use 3.3 V logic on every GPIO.

| Component | Supply | Other connections |
| --- | --- | --- |
| ILI9341 + XPT2046 | Module-rated VCC, 5 V on the tested display only | CS1 = LCD CS, CS2 = touch CS, RES = LCD reset |
| microSD socket | Regulated 3.3 V at VDD | VSS goes to GND |
| Camera breakout | Rated VIN on the carrier | Use a carrier with regulation and ESP32-compatible I/O |

Use the [LCD / Touch column](../README.md#pinout) for both controllers. Connect separate touch headers to the same SPI bus. Leave PEN / T_IRQ open. The tested board powers its backlight internally, so BLK stays open. Check the backlight circuit on other displays.

## microSD socket

Use a direct 3.3 V socket or a breakout supporting **1-bit SDMMC**. The prebuilt firmware needs bidirectional CMD and DAT0. SPI-only adapters with one-way level shifters will not work.

| Card contact | Signal | ESP32S3 | Pull-up to 3.3 V |
| ---: | --- | --- | --- |
| 1 | DAT2 | | 10 kOhm |
| 2 | DAT3 / CS | | 10 kOhm |
| 3 | CMD | 38 | 10 kOhm |
| 4 | VDD | 3V3 | |
| 5 | CLK | 39 | |
| 6 | VSS | GND | |
| 7 | DAT0 | 40 | 10 kOhm |
| 8 | DAT1 | | 10 kOhm |

Use one resistor per marked line if the breakout lacks pull-ups. DAT1, DAT2 and DAT3 connect only to their pull-ups. The card uses no SPI chip select. A separate mechanical card-detect switch can stay open. Check the socket drawing for pad order.

[Card contact numbers](https://github.com/espressif/arduino-esp32/blob/3.3.4/libraries/SD_MMC/README.md) &middot; [Espressif pull-up requirements](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/peripherals/sd_pullup_requirements.html)

## Camera

The tested sensor is the **OV3660** (3 MP, ID `0x3660`). Choose an 8-bit parallel DVP module with JPEG output and a 20 MHz XCLK input. The [camera driver](https://github.com/espressif/esp32-camera#supported-sensor) also supports OV2640 and OV5640. These alternatives have not been tested here.

Wire the [Camera column](../README.md#pinout) by signal name. SCCB SDA and SCL may be labeled SIOD and SIOC. D0 through D7 correspond to Y2 through Y9 on modules using those labels. Check connector orientation and pin order. A bare camera ribbon requires a matching powered adapter. The carrier must handle power-up, PWDN and RESET because the firmware drives neither control pin.

The phone boots without a camera. Leave those pins free if you omit it. Preview is 320 x 240 and still photos reach 1600 x 1200.

## Serial connections

| ESP32S3 | ESP32 WROOM | USB-to-UART adapter |
| --- | --- | --- |
| 21 | 17 | |
| 42 | 16 | |
| 43 | | RX |
| 44 | | TX |
| GND | GND | GND |

The inter-board link runs at 115200 baud, 8N1. Use the S3 board's USB-to-UART port for flashing. If it has no bridge, use the adapter column with 3.3 V logic and power the board separately. Leave native USB disconnected because GPIO19 and GPIO20 drive the display. Program the WROOM through its own serial port.

## First flash

These commands assume blank boards. Back up existing flash and card files first.
The merged WROOM image replaces all 4 MiB, including Bluetooth pairings.

1. Extract the full firmware ZIP from Releases and copy the **contents** of `card/` to the root of the microSD.
2. Open a terminal in the extracted folder. Run `python -m pip install esptool==5.1.0`.
3. Connect each board to its own USB port in turn. Replace `PORT` with that board's serial port.

**ESP32 WROOM**

```sh
python -m esptool --chip esp32 --port PORT --baud 115200 write-flash 0x0 wroom/merged.bin
```

**ESP32S3 with Interfaz Loader and N95-8GB in slot A**

```sh
python -m esptool --chip esp32s3 --port PORT --baud 115200 write-flash 0x0 s3/bootloader.bin 0x8000 s3/partitions.bin 0x10000 s3/InterfazLoader.bin 0x110000 card/Interfaz/Firmware/N95-8GB/app.bin
```

If automatic reset fails, hold BOOT, tap EN/RESET, release BOOT and retry.
Insert the card and restart both boards. Use the buttons to open **Applications > Touch calibration** on N95-8GB.

To check the wiring, open the S3 serial monitor at 115200 baud and restart. Look for `sd=1` in the `LOADER_READY` line and `psram=8388608` in the phone startup line. Test the buttons before calibrating touch. If you fitted a camera, take a photo and open it in Gallery.

## Switching and updating firmware

The loader starts the last selected firmware after five seconds. Press a key to stop the timer. Use Up, Down and Center to choose a firmware.
Return from the S60 menu with **Options > Interfaz Loader**.

The card holds all three builds. Two 7 MiB slots can be installed at once.
To update, copy the new firmware folder with its matching `app.bin` and `manifest.json` into `/Interfaz/Firmware/` and select it in the loader.
Choose a slot and confirm replacement if it is occupied. Keep power connected until installation finishes.
