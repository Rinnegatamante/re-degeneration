"""Validate the C DTRZ parser and all streams against a local reference cache.
No APK, extracted game content or reference binary is distributed.
"""
import argparse,ctypes as C,hashlib,lzma,struct,subprocess,zipfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
parser=argparse.ArgumentParser();parser.add_argument('apk',type=Path);parser.add_argument('cache',type=Path);parser.add_argument('--native-cache',type=Path);args=parser.parse_args()
with zipfile.ZipFile(args.apk) as z:data=z.read('assets/main.dz')
assert hashlib.sha256(data).hexdigest()=='1de13896c0f2b1805d3808e72d9e95a7f181b2805dfc966d4a606d134f77927e'
class Entry(C.Structure):
    _fields_=[('path',C.c_char*128),('offset',C.c_uint32),('packed',C.c_uint32),('unpacked',C.c_uint32)]
lib=ROOT/'build/loader_probe/dtrz_test.dll'
subprocess.run(['gcc','-O2','-shared','-Wall','-Wextra','-Werror',str(ROOT/'src/dtrz.c'),'-o',str(lib)],check=True)
d=C.CDLL(str(lib));d.rdg_dtrz_parse.argtypes=[C.c_void_p,C.c_size_t,C.POINTER(Entry)];d.rdg_dtrz_parse.restype=C.c_int
entries=(Entry*47)();assert d.rdg_dtrz_parse(data,len(data),entries)==0
for e in entries:
    path=e.path.decode();stream=data[e.offset:e.offset+e.packed]
    dec=lzma.LZMADecompressor(format=lzma.FORMAT_RAW,filters=[dict(id=lzma.FILTER_LZMA1,dict_size=65536,lc=3,lp=0,pb=2)])
    x=dec.decompress(stream[13:],max_length=e.unpacked)
    assert len(x)==e.unpacked and x==(args.cache/path).read_bytes(),path
    if args.native_cache:assert x==(args.native_cache/path).read_bytes(),path
print('DTRZ: 47/47 exact reference files,',sum(e.unpacked for e in entries),'bytes',flush=True)
assert d.rdg_dtrz_parse(data,len(data)-1,entries)!=0
for offset,change in [(0,b'BAD!'),(4,b'\xff\xff'),(8,b'\x01'),(9,b'../'),(0x660,b'\x00\x00'),(0x77a,b'\xff'*4),(0x77e,b'\xff'*4),(0xa6a,b'\x00')]:
    modified=bytearray(data);modified[offset:offset+len(change)]=change
    assert d.rdg_dtrz_parse(bytes(modified),len(modified),entries)!=0,hex(offset)
print('DTRZ: 9/9 malformed inputs rejected',flush=True)
