"""Build the three phone profiles, the loader application and the keyboard bridge."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
S3 = ('esp32:esp32:esp32s3:FlashMode=qio,FlashSize=16M,PSRAM=opi,'
      'PartitionScheme=huge_app,CDCOnBoot=default,USBMode=hwcdc,'
      'DFUOnBoot=default,MSCOnBoot=default,UploadSpeed=115200,EraseFlash=none')
WROOM = ('esp32:esp32:esp32:FlashMode=dio,FlashFreq=40,FlashSize=4M,'
         'PSRAM=disabled,PartitionScheme=min_spiffs,UploadSpeed=115200')
PHONES = {'N95-8GB': '', 'N95-1': '-DINTERFAZ_S60_N95_1=1', 'N70': '-DINTERFAZ_PROFILE_N70=1'}

def cli():
    path = 'Arduino IDE/resources/app/lib/backend/resources/arduino-cli.exe'
    candidates = [os.getenv('ARDUINO_CLI'), shutil.which('arduino-cli'),
                  Path(os.getenv('ProgramFiles', '/nonexistent')) / path,
                  Path.home() / 'AppData/Local/Programs' / path]
    for entry in candidates:
        if entry and Path(entry).is_file():
            return str(entry)
    raise SystemExit('Set ARDUINO_CLI or add arduino-cli to PATH.')

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('component', choices=[*PHONES, 'loader', 'wroom'])
    parser.add_argument('--jobs', type=int, default=4)
    args = parser.parse_args()
    name = args.component
    folder = {'loader': 'loader/InterfazLoader', 'wroom': 'keyboard/KeyboardTest'}.get(name, 'firmware/S60Simulator')
    source = ROOT / 'simulator' / folder
    out = ROOT / 'build' / name
    sketch = out / 'sketch' / source.name
    if sketch.exists():
        if sketch.resolve().parent != out.resolve() / 'sketch':
            raise SystemExit('Invalid temporary build directory.')
        shutil.rmtree(sketch)
    shutil.copytree(source, sketch)
    if name in PHONES:
        for header in ['sdk/include/faz_api.h', 'keyboard/KeyboardTest/obex_wire.h']:
            shutil.copy2(ROOT / 'simulator' / header, sketch)
    cmd = [cli(), 'compile', '--jobs', str(args.jobs)]
    config = Path.home() / '.arduinoIDE/arduino-cli.yaml'
    if config.is_file():
        cmd.extend(['--config-file', str(config)])
    cmd.extend(['--fqbn', WROOM if name == 'wroom' else S3, '--build-path', out / 'cache',
                '--output-dir', out / 'images', '--warnings', 'all', '--libraries', ROOT / 'simulator/libraries'])
    paths = {str(Path.home()), Path.home().as_posix(), str(ROOT), ROOT.as_posix()}
    if os.name == 'nt':
        paths.update(x[0].swapcase() + x[1:] for x in list(paths))
    flags = ['"-ffile-prefix-map=' + x + '=build-user"' if ' ' in x else '-ffile-prefix-map=' + x + '=build-user' for x in sorted(paths)]
    if PHONES.get(name):
        flags.append(PHONES[name])
    for language in ('c', 'cpp'):
        cmd.extend(['--build-property', 'compiler.' + language + '.extra_flags=' + ' '.join(flags)])
    if name == 'wroom':
        cmd.extend(['--build-property', 'compiler.c.elf.extra_flags=-Wl,--wrap=xTaskCreatePinnedToCore'])
    else:
        cmd.extend(['--build-property', 'upload.maximum_size=' + str(1048576 if name == 'loader' else 7340032)])
    subprocess.run([*map(str, cmd), str(sketch)], cwd=ROOT, check=True)
    print('Output:', out / 'images')

if __name__ == '__main__':
    main()
