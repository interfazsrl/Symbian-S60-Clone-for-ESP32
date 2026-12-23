"""Pair this local Web Bridge with the S3 through USB, without printing its token."""
import argparse
import json
import time
from pathlib import Path
import serial


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--port', required=True)
    p.add_argument('--config', type=Path, default=Path(__file__).resolve().parents[1] / 'private/web-bridge/client.json')
    a = p.parse_args()
    data = json.loads(a.config.read_text())
    device = serial.Serial(port=None, baudrate=115200, timeout=.25, write_timeout=5)
    device.dtr = False
    device.rts = False
    device.port = a.port
    device.open()
    try:
        device.reset_input_buffer()
        device.write(('^' + json.dumps(data) + '\n').encode('ascii'))
        until = time.monotonic() + 15
        while time.monotonic() < until:
            line = device.readline().decode(errors='replace').strip()
            if line.startswith('WEB_CONFIG '):
                if line != 'WEB_CONFIG ok=1':
                    raise RuntimeError('S3 could not save bridge configuration')
                print('Bridge settings saved on microSD.')
                return
        raise RuntimeError('No configuration acknowledgement')
    finally:
        device.close()


if __name__ == '__main__':
    main()
