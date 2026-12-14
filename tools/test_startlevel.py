"""Verify the development start-level marker on the pinned local game image."""
import ctypes as C
import hashlib
import struct
import subprocess
from pathlib import Path

root=Path(__file__).resolve().parents[1]
raw=(root/"analysis/s3e-unpacked.bin").read_bytes()
assert hashlib.sha256(raw).hexdigest()=="66b4987fbc419be8b4c91e0d0ee1f57fd8cb40771e92ee7c38658b799fb5e5fd"
code=raw[0x24d0c:]
out=root/"build/loader_probe/startlevel_test.dll"
subprocess.run(["gcc","-O2","-shared","-Wall","-Wextra","-Werror",
    str(root/"src/startlevel.c"),"-o",str(out)],check=True)
lib=C.CDLL(str(out))
lib.rdg_startlevel_patch.argtypes=[C.c_void_p,*([C.c_uint32]*4)]
lib.rdg_startlevel_patch.restype=C.c_int
base=0x10000000
offsets=(0x718ac,0x718b8,0x718c0)
targets=(0x157a94,0x157aab,0x157ab5)
relocated=bytearray(code)
for offset,target in zip(offsets,targets):
    assert struct.unpack_from("<I",code,offset)[0]==0x4a000000+target
    struct.pack_into("<I",relocated,offset,base+target)
for replacement in ((0x20000000,0,0),(0x20000000,0x20000100,0x20000200)):
    b=C.create_string_buffer(bytes(relocated))
    expected=bytearray(relocated)
    for offset,value in zip(offsets,replacement):
        if value:struct.pack_into("<I",expected,offset,value)
    assert lib.rdg_startlevel_patch(b,base,*replacement)==(3 if replacement[1] else 1)
    assert b.raw[:-1]==expected
    assert lib.rdg_startlevel_patch(b,base,*replacement)==0
for offset in (0x7185c,*offsets,*targets):
    corrupt=bytearray(relocated);corrupt[offset]^=1
    b=C.create_string_buffer(bytes(corrupt))
    assert not lib.rdg_startlevel_patch(b,base,0x20000000,0x20000100,0x20000200)
    assert b.raw[:-1]==corrupt
print("startlevel: both reference pointer-patch paths and seven signature failures passed")
