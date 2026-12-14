"""Run the original ARM autotap parser with mocked filesystem and libc scanf.

The test covers the shared valid input domain. The rebuilt parser deliberately
rejects overflow and out-of-screen coordinates that the original accepts.
"""
import ctypes as C
import hashlib
import json
import struct
import subprocess
import sys
from pathlib import Path

root=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root/"build/python_deps"))
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_ARM,UC_HOOK_CODE
from unicorn.arm_const import *

raw=(root/"analysis/segment0.bin").read_bytes()
rw=(root/"analysis/segment1.bin").read_bytes()
inv=json.loads((root/"analysis/inventory.json").read_text())
assert inv["vpk_sha256"]=="a8d20b47b482ddb4b55eaed3c327dae57379c6a84a88e866932b397e3e331598"
for data,seg in zip((raw,rw),inv["segments"]):
    assert hashlib.sha256(data).hexdigest()==seg["sha256"]
u=Uc(UC_ARCH_ARM,UC_MODE_ARM)
for a,n in ((0x81000000,0xc0000),(0x810d0000,0x250000),(0x20000000,0x10000)):
    u.mem_map(a,n)
u.mem_write(0x81000000,raw);u.mem_write(0x810d0000,rw)
stop=0x20000000;sp=0x2000f000
regs=(UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3)
lines=iter(())
crt=C.CDLL("msvcrt.dll")
crt.sscanf.restype=C.c_int

def readstr(a,n=256):
    return bytes(u.mem_read(a,n)).split(b"\0",1)[0]

def wr(a,value):
    u.mem_write(a,struct.pack("<I",value&0xffffffff))

def ret(value=0):
    u.reg_write(regs[0],value&0xffffffff)
    u.reg_write(UC_ARM_REG_PC,u.reg_read(UC_ARM_REG_LR))

def hook(cpu,addr,size,_):
    r=[u.reg_read(x) for x in regs]
    if addr==0x810a08c0:
        u.reg_write(regs[1],0);ret(1000000)
    elif addr==0x8108d9b8:
        assert readstr(r[0])==b"ux0:data/redegeneration/autotap.txt"
        ret(1)
    elif addr==0x8108d6b0:
        line=next(lines,None)
        if line is None:ret(0)
        else:
            assert len(line)<r[1]
            u.mem_write(r[0],line+b"\0");ret(r[0])
    elif addr==0x8109144c:
        assert readstr(r[1])==b"%u %15s %i %i %u"
        at=C.c_uint();kind=C.create_string_buffer(16);x=C.c_int();y=C.c_int();duration=C.c_uint()
        n=crt.sscanf(C.c_char_p(readstr(r[0])),C.c_char_p(b"%u %15s %i %i %u"),
                     C.byref(at),kind,C.byref(x),C.byref(y),C.byref(duration))
        stack=u.reg_read(UC_ARM_REG_SP)
        xp,yp,dp=struct.unpack("<III",u.mem_read(stack,12))
        if n>=1:wr(r[2],at.value)
        if n>=2:u.mem_write(r[3],kind.raw)
        if n>=3:wr(xp,x.value)
        if n>=4:wr(yp,y.value)
        if n>=5:wr(dp,duration.value)
        ret(n)
    elif addr==0x81090180:
        u.mem_write(r[0],bytes([r[1]&255])*r[2]);ret(r[0])
    else:ret()

for a in (0x810a08c0,0x8108d9b8,0x8108d6b0,0x8109144c,0x8108d3f8,
          0x8101c354,0x8109fbc0,0x8109fbf0,0x8109fbd0,0x81090180):
    u.hook_add(UC_HOOK_CODE,hook,begin=a,end=a)

class Event(C.Structure):
    _fields_=[("at",C.c_uint32),("duration",C.c_uint32),("kind",C.c_int),("x",C.c_int),("y",C.c_int)]
class Hold(C.Structure):
    _fields_=[("end",C.c_uint32),("kind",C.c_int),("x",C.c_int),("y",C.c_int)]
class Script(C.Structure):
    _fields_=[("epoch",C.c_uint64),("count",C.c_uint),("next",C.c_uint),("contact_active",C.c_int),
              ("contact",Hold),("holds",Hold*8),("events",Event*256)]
out=root/"build/loader_probe/optional_text_oracle.dll"
subprocess.run(["gcc","-O2","-shared","-Wall","-Wextra","-Werror","-I",str(root/"src"),
    str(root/"tests/optional_input_text_fixture.c"),str(root/"src/optional_input.c"),
    "-o",str(out)],check=True)
lib=C.CDLL(str(out))
lib.rdg_load_text.argtypes=[C.POINTER(Script),C.c_char_p]
lib.rdg_load_text.restype=C.c_uint

def compare(text):
    global lines
    lines=iter(text.splitlines(keepends=True))
    u.mem_write(0x810f0f10,b"\0"*0x2000)
    u.reg_write(regs[0],stop+0x20)
    u.reg_write(UC_ARM_REG_SP,sp);u.reg_write(UC_ARM_REG_LR,stop|1)
    u.emu_start(0x8101a681,stop,count=2000000,timeout=5000000)
    assert u.reg_read(UC_ARM_REG_PC)==stop
    n=struct.unpack("<I",u.mem_read(0x810f1018,4))[0]
    expected=bytes(u.mem_read(0x810f1130,n*20)) if n else b""
    s=Script();actual=lib.rdg_load_text(C.byref(s),text)
    assert actual==n,(actual,n)
    got=C.string_at(C.addressof(s.events),n*20)
    assert got==expected,[(i,struct.unpack_from("<IIiii",expected,i*20),struct.unpack_from("<IIiii",got,i*20))
                          for i in range(n) if got[i*20:(i+1)*20]!=expected[i*20:(i+1)*20]]
    print("reference parser exact",n,"events",flush=True)

compare(b"# comment\n16 tap 480 270\n20 key 23\n24 btn 0x4000 90\n32 stick 0 255 0\n"
        b"44 stick 128 128 33\n45 tap 0 0 1\n80 key 24 0\n90 unknown 1 1\n"
        b"100 btn 010 120\n110 tap 959 543 60 # comment\n")
compare(b"".join(f"{i} btn 8\n".encode() for i in range(300)))
