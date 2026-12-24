"""Check the published card and compare the pin table with the firmware."""
import hashlib
import json
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]
SKETCH = ROOT / 'simulator/firmware/S60Simulator'


class Hardware(unittest.TestCase):
    def test_connections(self):
        table = (ROOT / 'README.md').read_text(encoding='utf-8').split('| ESP32S3 |', 1)[1]
        lines = table.split('\n\n', 1)[0].splitlines()[2:]
        rows = [[c.strip() for c in line.split('|')[1:-1]] for line in lines]
        self.assertTrue(all(len(row) == 7 for row in rows))
        for s3, wroom, key, ground, screen, card, camera in rows:
            self.assertTrue(not s3 or s3.isdigit())
            self.assertTrue(not wroom or wroom.isdigit())
            if key:
                self.assertEqual(key, key.upper())
                self.assertEqual(ground, 'GND')
                self.assertTrue(wroom and not any((s3, screen, card, camera)))
            else:
                self.assertEqual(sum(bool(x) for x in (s3, wroom, ground, screen, card, camera)), 2)
        board = (SKETCH / 'hardware/board_pins.h').read_text()
        pins = dict(re.findall(r'constexpr int k(\w+) = (\d+);', board))
        self.assertEqual([(r[0], r[1]) for r in rows if r[0] and r[1]],
                         [(pins['KeyboardRx'], '17'), (pins['KeyboardTx'], '16')])
        keys = (ROOT / 'simulator/keyboard/KeyboardTest/KeyboardTest.ino').read_text()
        labels = {'LEFT_KEY':'LEFT SOFTKEY', 'RIGHT_KEY':'RIGHT SOFTKEY', 'OK':'CENTER',
                  'CALL_ACCEPT':'CALL', 'CALL_CLOSE':'END', 'BACKSPACE':'C / BACKSPACE'}
        actual = [(pin, labels.get(key, key)) for key, pin in re.findall(r'\{"([A-Z_]+)", (\d+), (?:false|true)\}', keys)]
        self.assertEqual([(r[1], r[2]) for r in rows if r[2]], actual)
        for column, signals in ((4, ['Clock','Mosi','Miso','Dc','Cs','Reset','TouchCs']),
                                (5, ['SdClock','SdCommand','SdData0'])):
            self.assertEqual([r[0] for r in rows if r[column] and r[0]], [pins[k] for k in signals])
        camera = dict(re.findall(r'\bcameraConfig\.pin_(\w+)\s*=\s*(\d+);', (SKETCH/'camera_session.h').read_text()))
        self.assertEqual({r[6].lower().replace(' ', '_'): r[0] for r in rows if r[6]}, camera)

    def test_external_microsd_socket(self):
        guide = (ROOT / 'docs/hardware.md').read_text(encoding='utf-8')
        table = guide.split('| Card contact |', 1)[1].split('\n\n', 1)[0]
        rows = [[cell.strip() for cell in line.split('|')[1:-1]]
                for line in table.splitlines()[2:]]
        for sketch in (SKETCH, ROOT / 'simulator/loader/InterfazLoader'):
            board = (sketch / 'hardware/board_pins.h').read_text()
            pins = dict(re.findall(r'constexpr int kSd(\w+) = (\d+);', board))
            self.assertEqual(rows, [
                ['1', 'DAT2', '', '10 kOhm'],
                ['2', 'DAT3 / CS', '', '10 kOhm'],
                ['3', 'CMD', pins['Command'], '10 kOhm'],
                ['4', 'VDD', '3V3', ''],
                ['5', 'CLK', pins['Clock'], ''],
                ['6', 'VSS', 'GND', ''],
                ['7', 'DAT0', pins['Data0'], '10 kOhm'],
                ['8', 'DAT1', '', '10 kOhm'],
            ])
            code = (sketch / (sketch.name + '.ino')).read_text(encoding='utf-8')
            self.assertRegex(code, r'SD_MMC\.begin\("/sdcard",\s*true,')

    def test_card(self):
        card = ROOT / 'card/Interfaz'
        self.assertEqual({p.name for p in card.iterdir()}, {'themes','themes-n95-1','themes-n70'})
        for name, count in [('themes', 4), ('themes-n95-1', 5), ('themes-n70', 1)]:
            paths = list((card/name).glob('*/theme.json'))
            self.assertEqual(len(paths), count)
            for path in paths:
                meta = json.loads(path.read_text(encoding='utf-8'))
                for asset in meta['assets'].values():
                    data = (path.parent / asset['file']).read_bytes()
                    pixels = asset['width'] * asset['height']
                    self.assertEqual(len(data), pixels * 2)
                    self.assertEqual(hashlib.sha256(data).hexdigest(), asset['sha256'])
                    if 'alpha' in asset:
                        self.assertEqual((path.parent / asset['alpha']).stat().st_size, pixels)


if __name__ == '__main__':
    unittest.main()
