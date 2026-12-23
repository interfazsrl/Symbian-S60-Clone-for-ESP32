# Flash the phone

[Pinout and power](../README.md#pinout) &middot; [Install packages](packages.md)

Use the original USB-to-UART base for the S3. GPIO19 and GPIO20 serve the display, so keep native USB disabled. The WROOM uses its own USB connection. The boards communicate at 115200 baud with 3.3 V UART logic.

The ILI9341 display and XPT2046 touch controller share CLK, MOSI and MISO. CS1 selects the LCD and CS2 selects touch. GPIO2 also reaches the small status LED. Leave the touch interrupt disconnected. Camera PWDN and RESET have no assigned GPIO.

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

## Switching and updating firmware

The loader starts the last selected firmware after five seconds. Press a key to stop the timer. Use Up, Down and Center to choose a firmware.
Return from the S60 menu with **Options > Interfaz Loader**.

The card holds all three builds. Two 7 MiB slots can be installed at once.
To update, copy the new firmware folder with its matching `app.bin` and `manifest.json` into `/Interfaz/Firmware/` and select it in the loader.
Choose a slot and confirm replacement if it is occupied. Keep power connected until installation finishes.
