"""Differentially test procedural HUD drawing using the local pinned ARM reference. No original data is emitted."""
import ctypes as C,sys,struct,subprocess,hashlib,random
from pathlib import Path
root=Path(__file__).resolve().parents[1];sys.path.insert(0,str(root/'build/python_deps'))
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_ARM,UC_HOOK_CODE
from unicorn.arm_const import *
b=(root/'analysis/segment0.bin').read_bytes();rw=(root/'analysis/segment1.bin').read_bytes();base=0x81000000
import json
inv=json.loads((root/'analysis/inventory.json').read_text())
for segment,expected in [(b,inv['segments'][0]),(rw,inv['segments'][1])]:
 assert hashlib.sha256(segment).hexdigest()==expected['sha256']
assert inv['vpk_sha256']=='a8d20b47b482ddb4b55eaed3c327dae57379c6a84a88e866932b397e3e331598'
cpu=Uc(UC_ARCH_ARM,UC_MODE_ARM)
for a,n in [(base,0xc0000),(0x810d0000,0x250000),(0x10000000,0x200000),(0x20000000,0x10000)]:cpu.mem_map(a,n)
cpu.mem_write(base,b);cpu.mem_write(0x810d0000,rw)
sp=0x2000f000;stop=0x20000000;src=0x10000000;dst=0x10100000
cpu.reg_write(UC_ARM_REG_C1_C0_2,0xf00000);cpu.reg_write(UC_ARM_REG_FPEXC,0x40000000)
# Only pure renderer functions and known libc leaf calls; no Vita calls.
def cstring(a):
 return bytes(cpu.mem_read(a,256)).split(b'\0')[0]
def ret(value):
 cpu.reg_write(UC_ARM_REG_R0,value&0xffffffff);cpu.reg_write(UC_ARM_REG_PC,cpu.reg_read(UC_ARM_REG_LR))
def hook(cpu,a,n,_):
 r=[cpu.reg_read(x) for x in [UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3]]
 if a in (0x81090178,0x810a06a0):cpu.mem_write(r[0],bytes(cpu.mem_read(r[1],r[2])));ret(r[0])
 elif a in (0x81090180,0x810a06c0):cpu.mem_write(r[0],bytes([r[1]&255])*r[2]);ret(r[0])
 elif a==0x81092280:ret(len(cstring(r[0])))
 elif a==0x81091dc8:
  x,y=cstring(r[0]),cstring(r[1]);ret((x>y)-(x<y))
 elif a==0x8108b130:ret(r[0]//r[1] if r[1] else 0)
for a in [0x81090178,0x810a06a0,0x81090180,0x810a06c0,0x81092280,0x81091dc8,0x8108b130]:cpu.hook_add(UC_HOOK_CODE,hook,begin=a,end=a)
def call(a,regs):
 for x,v in zip([UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3],regs):cpu.reg_write(x,v)
 cpu.reg_write(UC_ARM_REG_SP,sp);cpu.reg_write(UC_ARM_REG_LR,stop|1);cpu.emu_start(a|1,stop,timeout=10000000,count=30000000)
 assert cpu.reg_read(UC_ARM_REG_PC)==stop,hex(cpu.reg_read(UC_ARM_REG_PC))
subprocess.run(['gcc','-O2','-shared','-Wall','-Wextra','-Werror',str(root/'src/hud_textures.c'),'-o',str(root/'build/loader_probe/hud_test.dll')],check=True)
dll=C.CDLL(str(root/'build/loader_probe/hud_test.dll'));dll.redegen_hud_atlas.argtypes=[C.c_void_p,C.c_void_p,C.c_int];dll.redegen_hud_glow.argtypes=[C.c_void_p,C.c_int,C.c_int]
N=512*256*4
fixtures=[bytes((i*37+(i>>10)*13)&255 for i in range(N)), random.Random(7).randbytes(N), bytes(N)]
for j,data in enumerate(fixtures):
 cpu.mem_write(src,data);out=C.create_string_buffer(N);orig=C.create_string_buffer(data)
 for lang in range(5):
  cpu.mem_write(0x810d00e8,struct.pack('<I',lang));cpu.mem_write(dst,bytes(N));call(0x81008fd4,[dst,src]);ref=bytes(cpu.mem_read(dst,N));dll.redegen_hud_atlas(out,orig,lang);got=out.raw
  assert ref==got,(j,lang,sum(x!=y for x,y in zip(ref,got)))
  print('atlas fixture',j,'language',lang,'exact',N,'bytes',flush=True)
w=h=128;scale=C.c_float(C.c_float(C.c_float(w/90).value*80).value/64).value
call(0x8100825c,[dst,w,h,struct.unpack('<I',struct.pack('<f',scale))[0]])
ref=bytes(cpu.mem_read(dst,w*h*3));out=C.create_string_buffer(w*h*3);dll.redegen_hud_glow(out,w,h)
assert ref==out.raw
print('glow exact',len(ref),'bytes')
