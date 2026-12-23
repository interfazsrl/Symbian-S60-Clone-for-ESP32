"""Create and verify native Interfaz FAZ packages (stored ZIP, schema 1)."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import zipfile
import zlib

ROOT=Path(__file__).resolve().parents[1]
def component(s):
    return isinstance(s,str) and 0<len(s)<=64 and bool(re.fullmatch(r'[A-Za-z0-9_-][A-Za-z0-9_.-]*',s)) and not s.endswith('.')
def relative(s):
    return isinstance(s,str) and 0<len(s)<=180 and len(s.split('/'))<=8 and all(component(p) for p in s.split('/'))
def elf_ok(b):
    return (52<=len(b)<=1048576 and b[:7]==b'\x7fELF\x01\x01\x01'
            and struct.unpack_from('<HH',b,16)==(3,94) and struct.unpack_from('<I',b,24)[0]!=0)
def verify(path):
    raw=Path(path).read_bytes()
    if not 22<=len(raw)<=33554432:raise ValueError('Package size')
    end=struct.unpack_from('<IHHHHIIH',raw,len(raw)-22)
    if end[0]!=0x06054b50 or end[1] or end[2] or end[3]!=end[4] or end[7] or not 1<=end[4]<=256 or end[5]+end[6]!=len(raw)-22:raise ValueError('ZIP directory')
    with zipfile.ZipFile(path) as z:
        infos=z.infolist();names=[];offset=0
        if len(infos)!=end[4]:raise ValueError('Entry count')
        for info in infos:
            n=info.filename
            if not relative(n) or info.compress_type!=0 or info.flag_bits&~0x800 or info.extra or info.comment or info.header_offset!=offset or info.file_size!=info.compress_size or (info.external_attr>>16)&0o170000==0o120000:raise ValueError('Unsupported ZIP entry')
            lower=n.lower()
            if any(old==lower or old.startswith(lower+'/') or lower.startswith(old+'/') for old in names):raise ValueError('Duplicate or overlapping paths')
            names.append(lower)
            h=struct.unpack_from('<IHHHHHIIIHH',raw,offset)
            encoded=n.encode('utf-8')
            if h[0]!=0x04034b50 or h[2]!=info.flag_bits or h[3]!=0 or h[6]!=info.CRC or h[7]!=info.file_size or h[8]!=info.file_size or h[9]!=len(encoded) or h[10] or raw[offset+30:offset+30+h[9]]!=encoded:raise ValueError('Local ZIP header mismatch')
            offset+=30+h[9]+h[8]
            if offset>end[6]:raise ValueError('Entry bounds')
            z.read(info) # Includes the ZIP CRC validation.
        if offset!=end[6] or 'manifest.json' not in z.namelist():raise ValueError('Manifest or entry gap')
        if z.getinfo('manifest.json').file_size>65536:raise ValueError('Manifest limit')
        m=json.loads(z.read('manifest.json'))
        if m.get('format')!='interfaz.faz' or m.get('schema')!=1 or m.get('product')!='esp32-s60':raise ValueError('Format')
        if m.get('id','')!=m.get('id','').lower() or not component(m.get('id')) or '.' not in m['id'] or not component(m.get('version')) or len(m['version'])>31 or not 1<=len(m.get('name',''))<=47 or m.get('type') not in ('app','game'):raise ValueError('Identity')
        if m.get('runtime')!={'name':'native-xtensa-s3-v1','api':1,'entry':'code/main.elf'} or m.get('screen')!=[240,320]:raise ValueError('Runtime')
        files=m.get('files',[])
        if len(files)!=len(infos)-1 or len({f['path'] for f in files})!=len(files) or {f['path'] for f in files}!=set(z.namelist())-{'manifest.json'}:raise ValueError('Payload list')
        for f in files:
            b=z.read(f['path'])
            if len(b)!=f['bytes'] or hashlib.sha256(b).hexdigest()!=f['sha256']:raise ValueError('Payload hash')
        if not elf_ok(z.read('code/main.elf')):raise ValueError('Expected S3 dynamic ELF with entry')
        icon=m.get('menu',{})
        if icon:
            if icon.get('width')!=44 or icon.get('height')!=44 or len(z.read(icon['icon']))!=44*44*2 or len(z.read(icon['mask']))!=44*44:raise ValueError('Icon')
    return m

def create(destination,metadata,files):
    m=dict(metadata);m['files']=[dict(path=n,bytes=len(b),sha256=hashlib.sha256(b).hexdigest()) for n,b in sorted(files.items())]
    destination=Path(destination);destination.parent.mkdir(parents=True,exist_ok=True)
    if destination.exists():raise FileExistsError('Release archives are immutable: '+str(destination))
    with zipfile.ZipFile(destination,'w',compression=zipfile.ZIP_STORED) as z:
        for name,data in [('manifest.json',(json.dumps(m,indent=2)+'\n').encode()),*sorted(files.items())]:
            info=zipfile.ZipInfo(name,(2026,11,19,0,0,0));info.compress_type=zipfile.ZIP_STORED;info.external_attr=0o100644<<16;z.writestr(info,data)
    verify(destination);return destination

def example(name,version,output,resources=None):
    from faz_build import build
    files={'code/main.elf':build(name).read_bytes()}
    m=dict(format='interfaz.faz',schema=1,product='esp32-s60',id='ro.interfaz.'+('nativepaint' if name=='paint' else 'snakes'),version=version,type='app' if name=='paint' else 'game',name='Native Paint' if name=='paint' else 'Snakes',runtime=dict(name='native-xtensa-s3-v1',api=1,entry='code/main.elf'),screen=[240,320])
    if name=='snakes':
        resource_file=Path(resources) if resources else ROOT/'build/snakes-sd/Interfaz/Apps/ro.interfaz.snakes/resources.ifzs'
        pack=resource_file.read_bytes();files['resources.ifzs']=pack
        for i in range(struct.unpack_from('<I',pack,8)[0]):
            n,off,size,crc=struct.unpack_from('<64sIII',pack,16+76*i)
            if n.split(b'\0')[0]==b'sprite/app-icon':
                icon=pack[off:off+size]
                if zlib.crc32(icon)!=crc or struct.unpack_from('<4H',icon)!=(44,44,1,0):raise ValueError('Icon resource')
                files['icons/menu.rgb565']=icon[8:8+3872];files['icons/menu.a8']=icon[8+3872:]
                m['menu']=dict(icon='icons/menu.rgb565',mask='icons/menu.a8',width=44,height=44)
                break
        if 'menu' not in m:raise ValueError('Original game icon missing')
    path=create(output,m,files);print(path);print(hashlib.sha256(path.read_bytes()).hexdigest())

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);sub=p.add_subparsers(dest='op',required=True)
    v=sub.add_parser('verify');v.add_argument('path',type=Path)
    c=sub.add_parser('pack');c.add_argument('folder',type=Path);c.add_argument('--output',type=Path,required=True)
    b=sub.add_parser('example');b.add_argument('app',choices=['paint','snakes']);b.add_argument('--version',required=True);b.add_argument('--output',type=Path,required=True);b.add_argument('--resources',type=Path)
    a=p.parse_args()
    if a.op=='verify':print(json.dumps(verify(a.path),indent=2))
    elif a.op=='example':example(a.app,a.version,a.output,a.resources)
    else:
        m=json.loads((a.folder/'manifest.json').read_text(encoding='utf-8'));m.pop('files',None);files={}
        for f in sorted(a.folder.rglob('*')):
            if f.is_symlink():raise ValueError('Symlinks are not package payload')
            if f.is_file() and f.relative_to(a.folder).as_posix()!='manifest.json':files[f.relative_to(a.folder).as_posix()]=f.read_bytes()
        print(create(a.output,m,files))
