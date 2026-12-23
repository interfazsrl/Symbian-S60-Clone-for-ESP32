"""Build the ESP-IDF boot stage separately from the loader application."""
from pathlib import Path
import os
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / 'simulator/loader'

def run(args, **kwargs):
    subprocess.run([str(x) for x in args], cwd=ROOT, check=True, **kwargs)

def bootloader():
    (ROOT/'build').mkdir(exist_ok=True)
    idf=Path(os.environ.get('INTERFAZ_IDF',ROOT/'external/esp-idf-loader-5.5')).resolve()
    envdir=Path(os.environ.get('INTERFAZ_IDF_ENV',ROOT/'private/toolchains/loader-idf-env')).resolve()
    scripts=envdir/('Scripts' if os.name=='nt' else 'bin');python=scripts/('python.exe' if os.name=='nt' else 'python')
    tool=Path(os.environ.get('INTERFAZ_XTENSA_BIN',ROOT/'private/toolchains/idf-tools/tools/xtensa-esp-elf/esp-14.2.0_20241119/xtensa-esp-elf/bin'))
    env=dict(os.environ,IDF_PATH=str(idf),IDF_PYTHON_ENV_PATH=str(envdir),IDF_PYTHON_CHECK_CONSTRAINTS='no',IDF_COMPONENT_MANAGER='0',IDF_SKIP_CHECK_SUBMODULES='1')
    env['PATH']=os.pathsep.join([str(scripts),str(tool),env['PATH']])
    config=ROOT/'build/loader-boot-sdkconfig'
    shutil.copy2(SOURCE/'bootloader/sdkconfig',config)
    components='bootloader esptool_py esp_hw_support esp_system freertos hal partition_table soc bootloader_support log spi_flash efuse newlib esp_tee esp_rom esp_common xtensa esp_mm esp_bootloader_format esp_security esp_app_format'.split()
    dirs=[idf/'components'/c for c in components]
    dirs += [idf/'components/bootloader/subproject/components/micro-ecc',SOURCE/'bootloader/bootloader_components/main']
    output=ROOT/'build/interfaz-bootloader-supported'
    run([scripts/'cmake','-G','Ninja','-S',idf/'components/bootloader/subproject','-B',output,
         '-DIDF_TARGET=esp32s3',f'-DIDF_PATH={idf}',f'-DSDKCONFIG={config}',
         f'-DPROJECT_SOURCE_DIR={SOURCE / "bootloader"}',f'-DPYTHON={python}',
         '-DCOMPONENT_DIRS='+';'.join(p.as_posix() for p in dirs)],env=env)
    run([scripts/'cmake','--build',output],env=env)
    image=output/'bootloader.bin'
    if not image.exists() or image.stat().st_size>0x8000:raise ValueError('Bootloader exceeds partition-table boundary')

if __name__ == '__main__':
    bootloader()
