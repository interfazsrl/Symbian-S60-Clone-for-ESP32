"""Create one microSD package from a compiled S3 application."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
from build import PHONES, ROOT


def identity(data):
    if not 288 <= len(data) <= 0x700000 or data[0] != 0xE9 or data[12:14] != b'\x09\x00':
        raise ValueError('Expected an ESP32-S3 app of at most 7 MiB')
    if struct.unpack_from('<I', data, 32)[0] != 0xABCD5432:
        raise ValueError('Missing ESP-IDF app descriptor')
    if data[23] != 1 or hashlib.sha256(data[:-32]).digest() != data[-32:]:
        raise ValueError('Invalid image digest')
    version = data[48:80].split(b'\0')[0].decode('ascii')
    profile = data[80:112].split(b'\0')[0].decode('ascii')
    if not 0 < len(version) <= 24 or profile not in PHONES:
        raise ValueError('Unknown profile or version')
    return profile, version


def package(profile, image, dest):
    data = image.read_bytes()
    actual, version = identity(data)
    if actual != profile:
        raise ValueError('Wrong profile: ' + actual)
    manifest = dict(format='interfaz-firmware', schema=1, id=profile, name=profile,
                    version=version, target='interfaz-s3cam-v1', layout='interfaz-16m-v1',
                    file='app.bin', size=len(data), sha256=hashlib.sha256(data).hexdigest())
    folder = dest / 'Interfaz' / 'Firmware' / profile
    folder.mkdir(exist_ok=True, parents=True)
    (folder / 'app.bin').write_bytes(data)
    (folder / 'manifest.json').write_text(json.dumps(manifest, indent=2)+'\n', encoding='utf-8')
    return folder


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('profile', choices=PHONES)
    profile = parser.parse_args().profile
    print(package(profile, ROOT / 'build' / profile / 'images/S60Simulator.ino.bin', ROOT / 'build/card'))
