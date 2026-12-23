"""Host package rejection tests; runtime and SD removal also need hardware tests."""
import hashlib
import json
from pathlib import Path
import struct
import sys
import tempfile
import unittest
import zipfile

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
from faz_package import create,verify

class FazTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory();self.root=Path(self.temp.name)
        b=bytearray(52);b[:7]=b'\x7fELF\x01\x01\x01';struct.pack_into('<HHI',b,16,3,94,1);struct.pack_into('<I',b,24,128)
        self.code=bytes(b)
        self.meta=dict(format='interfaz.faz',schema=1,product='esp32-s60',id='ro.interfaz.test',version='1.0.0',name='Test',type='app',runtime=dict(name='native-xtensa-s3-v1',api=1,entry='code/main.elf'),screen=[240,320])
        self.valid=create(self.root/'valid.faz',self.meta,{'code/main.elf':self.code,'data/example.txt':b'Example'})
    def tearDown(self):self.temp.cleanup()
    def rewrite(self,edit):
        with zipfile.ZipFile(self.valid) as z:entries=[(i.filename,z.read(i)) for i in z.infolist()]
        entries=edit(entries)
        target=self.root/'invalid.faz'
        with zipfile.ZipFile(target,'w',compression=zipfile.ZIP_STORED) as z:
            for n,b in entries:z.writestr(n,b)
        return target
    def test_roundtrip(self):
        self.assertEqual(verify(self.valid)['id'],'ro.interfaz.test')
        self.assertEqual(verify(self.valid)['runtime']['entry'],'code/main.elf')
    def test_hash_even_with_valid_zip_crc(self):
        target=self.rewrite(lambda e:[(n,b+b'!' if n=='data/example.txt' else b) for n,b in e])
        with self.assertRaisesRegex(ValueError,'Payload hash'):verify(target)
    def test_traversal_and_fat_aliases(self):
        for bad in ('../outside','/absolute','A/../b','C:/other','a\\b','a.','x/./y'):
            with self.subTest(path=bad):
                target=self.rewrite(lambda e:e+[(bad,b'x')])
                with self.assertRaises(ValueError):verify(target)
        target=self.rewrite(lambda e:e+[('CODE/main.elf',self.code)])
        with self.assertRaisesRegex(ValueError,'Duplicate'):verify(target)
    def test_unlisted_files_and_unsupported_runtime(self):
        target=self.rewrite(lambda e:e+[('extra.txt',b'x')])
        with self.assertRaisesRegex(ValueError,'Payload list'):verify(target)
        def change(e):
            m=json.loads(e[0][1]);m['runtime']['api']=2;return [(e[0][0],json.dumps(m).encode())]+e[1:]
        with self.assertRaisesRegex(ValueError,'Runtime'):verify(self.rewrite(change))
    def test_local_header_mismatch_and_truncation(self):
        raw=bytearray(self.valid.read_bytes());raw[30]=ord('M');target=self.root/'header.faz';target.write_bytes(raw)
        with self.assertRaises(ValueError):verify(target)
        target.write_bytes(self.valid.read_bytes()[:-1])
        with self.assertRaises(ValueError):verify(target)
    def test_wrong_architecture_rejected(self):
        b=bytearray(self.code);struct.pack_into('<H',b,18,40)
        with self.assertRaisesRegex(ValueError,'S3 dynamic ELF'):create(self.root/'arm.faz',self.meta,{'code/main.elf':bytes(b)})
    def test_existing_release_not_overwritten(self):
        before=hashlib.sha256(self.valid.read_bytes()).digest()
        with self.assertRaises(FileExistsError):create(self.valid,self.meta,{'code/main.elf':self.code})
        self.assertEqual(before,hashlib.sha256(self.valid.read_bytes()).digest())

if __name__=='__main__':unittest.main()
