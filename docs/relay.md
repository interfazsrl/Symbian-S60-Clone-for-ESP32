# Assisted browsing

Direct mode runs on the ESP32-S3. Assisted mode renders pages in a temporary Chromium session on a computer you control. No server is configured by default.

## Set up the computer

Use Python 3.11 or newer. From the project root, replace `LAN_ADDRESS` with the computer's private IPv4 address. Keep the computer and phone on the same trusted network.

```sh
python -m pip install -r tools/web_bridge_requirements.txt
python -m playwright install chromium
python tools/web_bridge.py init --host LAN_ADDRESS
python tools/web_bridge.py serve
```

Run `init` once. It creates a certificate and a random access key in `private/web-bridge/`. Keep this directory private. Leave the service running and allow TCP port 8443 only on your local network.

## Pair the phone

1. Insert the microSD card and start one of the three S60 profiles. Connect the ESP32-S3 over USB and close any serial monitor.
2. In another terminal, run `python tools/provision_web_bridge.py --port SERIAL_PORT` using the S3 port.
3. Connect the phone to Wi-Fi. Open **Web > Options > Assisted mode**.

Alternatively, copy `private/web-bridge/client.json` to `/Interfaz/Web/bridge.json` on the card before starting Web. The file contains the access key. Keep it out of shared card images. Never copy the server key to the card.

Choose **Direct mode** to switch back. Stop the service with Ctrl+C.
