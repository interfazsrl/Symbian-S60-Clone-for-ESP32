"""Build a standalone Xtensa S3 application ELF (no firmware linking)."""
import argparse
import os
from pathlib import Path
import subprocess

ROOT=Path(__file__).resolve().parents[1]
def compiler():
    override=os.environ.get('FAZ_XTENSA_CXX')
    if override:return Path(override)
    root=Path(os.environ['LOCALAPPDATA'])/'Arduino15/packages/esp32/tools/esp-x32'
    return sorted(root.glob('*/bin/xtensa-esp32s3-elf-g++.exe'))[-1]

def build(name,source=None):
    if not source and name != 'paint':
        raise ValueError('Provide the application directory with --source.')
    if name in ('', '.', '..') or Path(name).name != name or ':' in name or '/' in name or chr(92) in name:
        raise ValueError('Invalid application name')
    source=Path(source) if source else ROOT/'simulator/sdk/examples/paint'
    out=ROOT/'build/faz'/name;out.mkdir(parents=True,exist_ok=True)
    cxx=compiler();main=source/('main.cpp' if (source/'main.cpp').exists() else 'main.c')
    flags=['-Os','-std=c++17','-fPIC','-mlongcalls','-mtext-section-literals','-nostdlib','-nostartfiles','-shared','-fvisibility=hidden','-fdata-sections','-ffunction-sections','-fno-exceptions','-fno-rtti','-fno-threadsafe-statics','-Wl,--gc-sections','-Wl,-e,app_main','-I'+str(ROOT/'simulator/sdk/include'),'-I'+str(source),'-I'+str(source/'engine')]
    target=out/'main.elf'
    subprocess.run([str(cxx),*flags,str(main),'-o',str(target)],check=True)
    subprocess.run([str(cxx.with_name(cxx.name.replace('g++','strip'))),'--strip-unneeded','--remove-section=.comment','--remove-section=.dynamic','--remove-section=.xt.lit','--remove-section=.xt.prop','--remove-section=.xtensa.info',str(target)],check=True)
    imports=subprocess.check_output([str(cxx.with_name(cxx.name.replace('g++','nm'))),'-D','--undefined-only',str(target)],text=True)
    (out/'imports.txt').write_text(imports);print(imports);print(target,target.stat().st_size)
    return target

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('app');p.add_argument('--source',type=Path);a=p.parse_args();build(a.app,a.source)
