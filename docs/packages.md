# Apps, games and themes

## Install a package

1. Copy the original `.faz` file to `/Interfaz/Packages/` on the microSD card. Create the folder if needed.
2. Start a phone firmware and open **X-plore** under **Applications** on either N95 or **My own** on N70.
3. Open **E: > Interfaz > Packages** and select the file. Choose **Yes**, check the name and version, then select **Continue**.
4. Wait for **Installation complete** and press **OK**.

Only install trusted packages. They run native ESP32-S3 code with access to firmware memory.

## Catalog

The firmware archive includes Native Paint as an installable package. X-plore is built into the firmware. The separate `ESP32-S60-App-SDK-v0.2.2.zip` contains source code and compiled ESP32-S3 modules for the other three apps. It excludes game resources, skin packs and all audio files.

| Title | Distribution | N95 and N95 8GB | N70 |
| --- | --- | --- | --- |
| X-plore | Built-in file manager | Applications | My own |
| [UltraMP3](../simulator/sdk/apps/ultramp3/) | SDK module 0.1.10 | Applications | My own |
| [Asphalt 4](../simulator/sdk/apps/asphalt4/) | SDK module 0.6.3 | Games | My own |
| [Snakes](../simulator/sdk/apps/snakes/) | SDK module 0.1.2 | Games | My own |
| Native Paint | `NativePaint-0.1.2.faz` | Applications | Tools > Manager |

To install an SDK module, [package it with compatible resources](../simulator/sdk/README.md) first. X-plore installs `.faz` archives. Copying a bare `main.elf` to the card will not install it.

## Update or remove

Install a newer version over the existing app to keep its data. All three profiles share installed apps and saves on the same card.

To uninstall, open **Applications > App. mgr.** on either N95 or **Tools > Manager** on N70. Select the app, then **Remove > Yes**. This deletes all installed versions, settings and saves for that app. The original `.faz` file stays on the card.

## Themes

Copy the theme folders with the firmware files, keeping their paths intact.

| Profile | Included themes | Card folder |
| --- | --- | --- |
| N95 8GB | Nokia Nseries 1 through 4 | `/Interfaz/themes/` |
| N95 classic (N95-1) | Nokia Nseries 1 through 4, Turquoise | `/Interfaz/themes-n95-1/` |
| N70 | Nokia | `/Interfaz/themes-n70/` |

On either N95, go to **Tools > Settings > General > Personalisation > Themes > General** and select a theme. On N70, open **Tools > Themes**.
