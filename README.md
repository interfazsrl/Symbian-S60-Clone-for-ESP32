# Symbian S60 Clone for ESP32

Three S60 phone interfaces on one ESP32-S3. Choose a firmware in Interfaz Loader, then use the touchscreen or the 12 physical buttons. An ESP32-WROOM handles the keys and Bluetooth.

**[Download the firmware and card files](https://github.com/interfazsrl/Symbian-S60-Clone-for-ESP32/releases/latest)** &middot; [Wire and flash the boards](docs/hardware.md) &middot; [Install apps and themes](docs/packages.md) &middot; [App SDK](simulator/sdk/README.md) &middot; [Set up assisted browsing](docs/relay.md)

<p align="center">
  <a href="docs/images/phone-front.jpg"><img src="docs/images/phone-front.jpg" width="38%" alt="Front of the ESP32 phone showing the S60 home screen and keypad"></a>
  <a href="docs/images/phone-back.jpg"><img src="docs/images/phone-back.jpg" width="38%" alt="Back of the ESP32 phone with the camera module"></a>
</p>

<p align="center">
  <a href="docs/images/phone-asphalt-4.jpg"><img src="docs/images/phone-asphalt-4.jpg" width="18%" alt="Asphalt 4 racing through a tunnel"></a>
  <a href="docs/images/phone-games.jpg"><img src="docs/images/phone-games.jpg" width="18%" alt="Games folder with Snakes and Asphalt 4"></a>
  <a href="docs/images/phone-ultramp3.jpg"><img src="docs/images/phone-ultramp3.jpg" width="18%" alt="UltraMP3 playing a track with the spectrum display"></a>
  <a href="docs/images/phone-x-plore.jpg"><img src="docs/images/phone-x-plore.jpg" width="18%" alt="X-plore browsing the microSD card"></a>
  <a href="docs/images/phone-applications.jpg"><img src="docs/images/phone-applications.jpg" width="18%" alt="Applications menu with Touch calibration selected"></a>
</p>

## Emulator screenshots

| N95 8GB | N95 classic | N70 |
| :---: | :---: | :---: |
| ![N95 8GB home screen](docs/images/n95-8gb-home.png) | ![N95 classic home screen](docs/images/n95-classic-home.png) | ![N70 home screen](docs/images/n70-home.png) |
| ![N95 8GB menu](docs/images/n95-8gb-menu.png) | ![N95 classic menu](docs/images/n95-classic-menu.png) | ![N70 menu](docs/images/n70-menu.png) |

## Interfaz Loader

<img src="docs/images/loader.png" alt="Interfaz Loader with N95 8GB in slot A and N70 in slot B" width="240">

Keep all three profiles on the microSD card. Two fit in flash at once. The loader starts the last selection after five seconds. Press any key to choose another profile.

## Pinout

Start with an **ESP32-S3** development board (16 MiB QIO flash, 8 MiB OPI PSRAM) and a **classic ESP32-WROOM** board (4 MiB flash). Add 12 buttons, a 240 x 320 ILI9341 display with XPT2046 touch, a 3.3 V microSD socket and an optional **OV3660** camera module.

[Check board compatibility and power](docs/hardware.md#board-selection) &middot; [All 8 microSD contacts](docs/hardware.md#microsd-socket) &middot; [Camera wiring](docs/hardware.md#camera)

Each row is one connection. Numbers are GPIOs. Each normally open button connects its WROOM pin to GND when pressed.

| ESP32S3 | ESP32 WROOM | Buttons | GND | LCD / Touch | microSD | Camera |
| ---: | ---: | --- | --- | --- | --- | --- |
| 21 | 17 | | | | | |
| 42 | 16 | | | | | |
| | 25 | LEFT SOFTKEY | GND | | | |
| | 26 | RIGHT SOFTKEY | GND | | | |
| | 18 | UP | GND | | | |
| | 19 | DOWN | GND | | | |
| | 21 | LEFT | GND | | | |
| | 22 | RIGHT | GND | | | |
| | 32 | CENTER | GND | | | |
| | 27 | MENU | GND | | | |
| | 33 | CALL | GND | | | |
| | 13 | END | GND | | | |
| | 14 | PENCIL | GND | | | |
| | 23 | C / BACKSPACE | GND | | | |
| 19 | | | | CLK / T_CLK | | |
| 20 | | | | MOSI / T_DIN | | |
| 3 | | | | MISO / T_DO | | |
| 14 | | | | DC | | |
| 47 | | | | CS1 | | |
| 1 | | | | RES | | |
| 2 | | | | CS2 | | |
| | | | GND | GND | | |
| | | | GND | | VSS | |
| 39 | | | | | CLK | |
| 38 | | | | | CMD | |
| 40 | | | | | DAT0 | |
| 15 | | | | | | XCLK |
| 13 | | | | | | PCLK |
| 6 | | | | | | VSYNC |
| 7 | | | | | | HREF |
| 4 | | | | | | SCCB SDA |
| 5 | | | | | | SCCB SCL |
| 11 | | | | | | D0 |
| 9 | | | | | | D1 |
| 8 | | | | | | D2 |
| 10 | | | | | | D3 |
| 12 | | | | | | D4 |
| 18 | | | | | | D5 |
| 17 | | | | | | D6 |
| 16 | | | | | | D7 |

- **microSD** - Use FAT32 and 1-bit SDMMC. Connect VDD to 3.3 V and VSS to GND. See the [socket table](docs/hardware.md#microsd-socket) for all five pull-ups, including DAT1, DAT2 and DAT3.
- **Power** - Use a common ground and 3.3 V logic. Check the [display and camera supply requirements](docs/hardware.md#power-and-display) before wiring.
- **Programming** - Use USB-to-UART. The display occupies native USB pins 19 and 20.

The prototype uses an ESP32-S3-CAM with the socket and OV3660 already wired. The external wiring above follows the same firmware pin assignments.

[Build from source](docs/build.md) &middot; [Third-party notices](NOTICE.md)
