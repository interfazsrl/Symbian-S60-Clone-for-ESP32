"""Offline checks for app identity and microSD packaging."""
import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
from package_phone import PHONES, identity, package


class PhoneImages(unittest.TestCase):
    def image(self, name):
        data = bytearray(512)
        data[0], data[12], data[23] = 0xE9, 9, 1
        data[32:36] = bytes.fromhex('3254cdab')
        data[48:53] = b'1.2.3'
        data[80:80+len(name)] = name.encode('ascii')
        return bytes(data) + hashlib.sha256(data).digest()

    def test_all_profiles(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp)
            image = path / 'test.bin'
            for name in PHONES:
                image.write_bytes(self.image(name))
                dest = package(name, image, path)
                meta = json.loads((dest/'manifest.json').read_text())
                self.assertEqual((meta['id'], meta['version']), (name, '1.2.3'))
                self.assertEqual(meta['sha256'], hashlib.sha256((dest/'app.bin').read_bytes()).hexdigest())
            image.write_bytes(self.image('N70'))
            with self.assertRaises(ValueError):
                package('N95-1', image, path)

    def test_invalid_images(self):
        data = self.image('N95-8GB')
        for bad in [data[:-1], data[:12] + bytes(2) + data[14:], data[:100], self.image('unknown')]:
            with self.assertRaises(ValueError):
                identity(bad)


if __name__ == '__main__':
    unittest.main()
