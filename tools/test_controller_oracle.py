"""Differential controller traces against the pinned ARM reference.
Only platform I/O is mocked; all controller decisions execute as original code.
"""
import ctypes as C,struct,subprocess,sys,hashlib,json,random
from pathlib import Path
root=Path(__file__).resolve().parents[1];sys.path.insert(0,str(root/'build/python_deps'))
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_ARM,UC_HOOK_CODE
from unicorn.arm_const import *
b=(root/'analysis/segment0.bin').read_bytes();rw=(root/'analysis/segment1.bin').read_bytes();inv=json.loads((root/'analysis/inventory.json').read_text())
assert inv['vpk_sha256']=='a8d20b47b482ddb4b55eaed3c327dae57379c6a84a88e866932b397e3e331598'
for raw,seg in zip((b,rw),inv['segments']):assert hashlib.sha256(raw).hexdigest()==seg['sha256']
u=Uc(UC_ARCH_ARM,UC_MODE_ARM)
for a,n in [(0x81000000,0xc0000),(0x810d0000,0x250000),(0x10000000,0x200000),(0x20000000,0x10000)]:u.mem_map(a,n)
u.mem_write(0x81000000,b);u.mem_write(0x810d0000,rw)
u.reg_write(UC_ARM_REG_C1_C0_2,0xf00000);u.reg_write(UC_ARM_REG_FPEXC,0x40000000)
stop=0x20000000;sp=0x2000f000;regs=[UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3]
state=0x810f0f10;hptr=0x10000000;dptr=0x10010000;motion=stop+0x20;key=stop+0x30
now=0;pad=(0,128,128,128,128);hud=[];drawn=[];ready=1;trace=[];focus_state=(0,0,0,0)
keypad_mode=0;guest=0x10080000
def signed(x):return C.c_int32(x).value
def wr(a,v):u.mem_write(a,struct.pack('<I',v&0xffffffff))
def ret(v=0):
 u.reg_write(regs[0],v&0xffffffff);u.reg_write(UC_ARM_REG_PC,u.reg_read(UC_ARM_REG_LR))
def hook(cpu,addr,n,_):
 global focus_state
 r=[u.reg_read(x) for x in regs]
 if addr==0x810a08c0:u.reg_write(regs[1],now>>32);ret(now)
 elif addr==0x8109fbb0:
  u.mem_write(r[1],struct.pack('<QIBBBB16x',now,*pad));ret(1)
 elif addr==0x810087a8:wr(r[0],hptr);ret(len(hud))
 elif addr==0x810087cc:ret(ready)
 elif addr==0x8100aa6c:wr(r[0],dptr);ret(len(drawn))
 elif addr==0x81009f7c:focus_state=tuple(map(signed,r));ret()
 elif addr==motion:trace.append(tuple(map(signed,r)));ret()
 elif addr==key:trace.append(('key',r[0],r[1]));ret()
 elif addr==0x81002ef8:ret(keypad_mode)
 elif addr==0x810013c4:ret(guest)
 elif addr==guest+0x3e9b0:trace.append(('keypad',r[0],r[1]));ret()
 elif addr==0x81090180:u.mem_write(r[0],bytes([r[1]&255])*r[2]);ret(r[0])
 elif addr==0x8108bc90:
  a=r[0]+(r[1]<<32);den=r[2]+(r[3]<<32);q,rem=divmod(a,den);u.reg_write(regs[1],q>>32);u.reg_write(regs[2],rem&0xffffffff);u.reg_write(regs[3],rem>>32);ret(q)
 elif addr==0x8108bb64:ret(struct.unpack('<I',struct.pack('<f',r[0]+(r[1]<<32)))[0])
 elif addr==0x8108b63c:
  a,b=map(signed,r[:2]);q=int(a/b);u.reg_write(regs[1],(a-q*b)&0xffffffff);ret(q)
 else:ret()
for a in [0x810a08c0,0x8109fbb0,0x810087a8,0x810087cc,0x8100aa6c,0x81009f7c,motion,key,0x81090180,0x8108bc90,0x8108bb64,0x8108b63c,0x81002ef8,0x8101a490,0x8101c354,0x810013c4,guest+0x3e9b0,guest+0x335ec,guest+0x335c8]:u.hook_add(UC_HOOK_CODE,hook,begin=a,end=a)
def call(a,args):
 for r,v in zip(regs,args):u.reg_write(r,v&0xffffffff)
 u.reg_write(UC_ARM_REG_SP,sp);u.reg_write(UC_ARM_REG_LR,stop|1);u.emu_start(a|1,stop,count=2000000,timeout=5000000)
 assert u.reg_read(UC_ARM_REG_PC)==stop
lib=root/'build/loader_probe/controller_test.dll';subprocess.run(['gcc','-O2','-shared','-Wall','-Wextra','-Werror','-ffp-contract=off',str(root/'src/controller_core.c'),str(root/'src/optional_input.c'),'-o',str(lib)],check=True)
dll=C.CDLL(str(lib))
class Pad(C.Structure):_fields_=[('buttons',C.c_uint32),('lx',C.c_uint8),('ly',C.c_uint8),('rx',C.c_uint8),('ry',C.c_uint8)]
class Hud(C.Structure):_fields_=[('identity',C.c_size_t)]+[(s,C.c_int) for s in ('x','y','w','h','kind','key')]
class Draw(C.Structure):_fields_=[('x',C.c_int16),('y',C.c_int16),('icon',C.c_uint8)]
F=C.CFUNCTYPE(None,C.c_void_p,C.c_int,C.c_int,C.c_int,C.c_int)
dll.rdg_controller_init.argtypes=[C.c_void_p,C.c_uint64]
dll.rdg_controller_tick.argtypes=[C.c_void_p,C.POINTER(Pad),C.c_int,C.POINTER(Hud),C.c_size_t,C.POINTER(Draw),C.c_size_t,C.c_uint64,F,F,C.c_void_p]
dll.rdg_stick_direction.argtypes=[C.c_int,C.c_int,C.POINTER(C.c_float),C.POINTER(C.c_float)];dll.rdg_stick_direction.restype=C.c_float
# Values below the deadzone must not overwrite the caller's initialized direction slots.
for x in range(256):
 for y in range(0,256,17):
  u.mem_write(hptr,b'\0'*8);call(0x8101a2d0,[x,y,hptr,hptr+4]);ref=struct.pack('<I',u.reg_read(UC_ARM_REG_S0))+bytes(u.mem_read(hptr,8));a=C.c_float();b=C.c_float();m=dll.rdg_stick_direction(x,y,C.byref(a),C.byref(b));got=struct.pack('<3f',m,a.value,b.value)
  assert got==ref,(x,y,struct.unpack('<3f',ref),(m,a.value,b.value))
print('stick direction exact',256*16,'cases',flush=True)
# Time offsets in ms; use fresh state for each trace.
N=(0,128,128,128,128)
def p(btn=0,lx=128,ly=128,rx=128,ry=128):return (btn,lx,ly,rx,ry)
def h(kind,key,x=820,y=330,w=64,h=64):return (kind,key,x,y,w,h)
def frames(seq,hud,ready=1,drawn=()):return [(t,v,hud,ready,drawn) for t,v in seq]
def hold(btn):return [(0,p(btn)),(16,p(btn)),(96,p(btn)),(128,N),(224,N),(400,N)]
cases={
 'neutral':frames([(0,N),(16,N),(120,N)],[]),
 'analog':frames([(0,N),(16,p(ly=0)),(32,p(ly=0)),(48,p(ly=0)),(160,p(ly=0)),(176,N),(200,p(rx=255)),(216,p(rx=255)),(240,N)],[]),
 'dpad-diagonal':frames([(0,N),(16,p(0x30)),(32,p(0x30)),(90,p(0x80)),(106,N)],[]),
 'menu':frames([(0,N),(16,p(64)),(120,p(64)),(400,p(64)),(520,p(64)),(536,N),(552,p(0x4000)),(680,N),(696,p(0x2000)),(800,N)], [h(4,0,100,100,700,50),h(4,1,100,160,700,50),h(4,2,100,220,700,50),h(2,5,0,490)]),
 'actions':frames([(0,N),(16,p(0x4000)),(32,N),(128,N),(150,p(0x500)),(166,N),(260,N),(280,p(8)),(296,N),(400,N),(416,p(0x2000)),(512,N)], [h(1,0),h(1,3,830,435),h(1,15,0,0),h(3,3,850,400)]),
 'aim-release':frames([(0,N),(16,p(0x200)),(32,p(0x200)),(128,p(0x200|0x4000)),(144,p(0x200|0x4000)),(240,p(0x200)),(256,N),(272,N),(400,N)], [h(1,0),h(1,16,860,290)]),
 'triangle':frames([(0,N),(16,p(0x1000)),(32,N),(48,N),(64,N),(80,N),(96,N),(112,N)],[]),
 'double-down':frames([(0,N),(16,p(64)),(32,N),(144,p(64)),(160,N),(176,N),(192,N),(208,N),(224,N),(240,N)],[]),
 'gui-dirs':frames([(0,N),(16,p(16)),(128,N),(144,p(64)),(256,N),(272,p(128)),(384,N),(400,p(32)),(512,N)],[h(2,i,50+100*i,100) for i in range(4)]),
 'fallback-draw':frames(hold(0x500),[],0,[(4,830,468)]),
 'fallback-buttons':frames([(0,N),(16,p(0x200)),(32,p(0x200|0x4000)),(64,N),(128,N),(400,N),(416,p(0x4000)),(544,N)],[],0),
}
# Oracle harness retains the local binary only. A failed trace is actionable,
# and must not be hidden by looser screenshot assertions.
for name,steps in cases.items():
 u.mem_write(state,b'\0'*0x2000);wr(state+0xf8,-1);epoch=1000000;wr(state+0xe8,epoch);wr(state+0xf0,epoch)
 s=C.create_string_buffer(4096);dll.rdg_controller_init(s,epoch);focus_state=(0,0,0,0);got_focus=[0,0,0,0];got=[]
 @F
 def emit(_,i,a,x,y):got.append((i,a,x,y))
 @F
 def foc(_,x,y,w,h):got_focus[:]=[x,y,w,h]
 for t,pad,hud,ready,drawn in steps:
  now=epoch+t*1000;trace.clear();got.clear();u.mem_write(hptr,b''.join(struct.pack('<Bb4h',*v) for v in hud));u.mem_write(dptr,b''.join(struct.pack('<Bxhh',*v) for v in drawn));call(0x8101a804,[motion|1,key|1]);ha=(Hud*len(hud))(*(Hud(0,x,y,w,h,k,c) for k,c,x,y,w,h in hud));da=(Draw*len(drawn))(*(Draw(x,y,k) for k,x,y in drawn));dll.rdg_controller_tick(s,C.byref(Pad(*pad)),ready,ha,len(hud),da,len(drawn),now,emit,foc,None)
  assert trace==got,(name,t,'motion',trace,got)
  assert focus_state==tuple(got_focus),(name,t,'focus',focus_state,got_focus)
 print('controller trace exact',name,len(steps),'ticks',flush=True)

# Scripted events are initialized here directly in the reference's BSS to
# exercise scheduling independently of the mocked filesystem.
class Event(C.Structure):
 _fields_=[('at',C.c_uint32),('duration',C.c_uint32),('kind',C.c_int),('x',C.c_int),('y',C.c_int)]
class Hold(C.Structure):
 _fields_=[('end',C.c_uint32),('kind',C.c_int),('x',C.c_int),('y',C.c_int)]
class Script(C.Structure):
 _fields_=[('epoch',C.c_uint64),('count',C.c_uint),('next',C.c_uint),('contact_active',C.c_int),('contact',Hold),('holds',Hold*8),('events',Event*256)]
K=C.CFUNCTYPE(None,C.c_void_p,C.c_int,C.c_int)
dll.rdg_script_init.argtypes=[C.POINTER(Script),C.c_uint64]
dll.rdg_script_tick.argtypes=[C.POINTER(Script),C.POINTER(Pad),C.c_uint64,F,K,C.c_void_p]
dll.rdg_keypad_tick.argtypes=[C.POINTER(C.c_uint32),C.POINTER(Pad),K,C.c_void_p]
@K
def emit_key(_,code,down):got.append(('key',code,down))
@K
def emit_keypad(_,code,down):got.append(('keypad',code,down))
@F
def script_motion(_,i,a,x,y):got.append((i,a,x,y))
def setup_optional(events):
 global s,script,previous
 u.mem_write(state,b'\0'*0x2000);wr(state+0xf8,-1)
 wr(state+0xe8,epoch);wr(state+0xf0,epoch);wr(guest+0x717ac,1)
 wr(0x810f1018,len(events))
 for i,e in enumerate(events):u.mem_write(0x810f1130+20*i,struct.pack('<IIiii',*e))
 s=C.create_string_buffer(4096);dll.rdg_controller_init(s,epoch)
 script=Script();dll.rdg_script_init(C.byref(script),epoch);script.count=len(events)
 for i,e in enumerate(events):script.events[i]=Event(*e)
 previous=C.c_uint32()

keypad_mode=1;hud=[];drawn=[];ready=1;setup_optional([])
keypad_steps=[(0,N),(8,p(0x4000)),(16,p(0x4000,95,160)),(24,p(0x4000,96,161)),(32,p(0x20,161,95)),(40,p(0x90,160,96)),(48,N),(56,p(0xf0|0x4000)),(64,N)]
for t,pad in keypad_steps:
 now=epoch+t*1000;trace.clear();got.clear();call(0x8101a804,[motion|1,key|1])
 dll.rdg_keypad_tick(C.byref(previous),C.byref(Pad(*pad)),emit_keypad,None)
 assert trace==got,('keypad',t,trace,got)
print('keypad trace exact',len(keypad_steps),'ticks',flush=True)

# Overlapping touches and keys serialize; button masks combine, and the
# last occupied stick slot wins over the hardware left stick.
events=[(16,32,0,400,200),(16,48,2,0x10,48),(16,48,3,200,100),
        (24,16,1,23,16),(24,24,2,0x4000,24),(24,16,3,10,250),
        (120,16,2,0x80,16),(120,16,2,0x20,16)]
for mode in (0,1):
 keypad_mode=mode;setup_optional(events);hud=[];drawn=[];ready=1;pad=N
 for t in range(0,177,8):
  now=epoch+t*1000;trace.clear();got.clear();call(0x8101a804,[motion|1,key|1])
  actual=Pad(*pad);dll.rdg_script_tick(C.byref(script),C.byref(actual),now,script_motion,emit_key,None)
  if mode:dll.rdg_keypad_tick(C.byref(previous),C.byref(actual),emit_keypad,None)
  else:dll.rdg_controller_tick(s,C.byref(actual),1,None,0,None,0,now,script_motion,foc,None)
  assert trace==got,('script',mode,t,trace,got)
 print('script trace exact',('keypad' if mode else 'touch'),23,'ticks',flush=True)

guest_raw=(root/'analysis/s3e-unpacked.bin').read_bytes()
assert hashlib.sha256(guest_raw).hexdigest()=='66b4987fbc419be8b4c91e0d0ee1f57fd8cb40771e92ee7c38658b799fb5e5fd'
guest_code=guest_raw[0x24d0c:];image=C.create_string_buffer(guest_code)
dll.rdg_keypad_patch.argtypes=[C.c_void_p];dll.rdg_keypad_patch.restype=C.c_uint
assert dll.rdg_keypad_patch(image)==3
expected=bytearray(guest_code)
for offset in (0x8b37e,0x548be,0x548a6):expected[offset:offset+2]=b'\x00\xbf'
assert image.raw[:-1]==expected
assert dll.rdg_keypad_patch(image)==0
print('keypad HUD patch: exactly three reference sites',flush=True)

parser_test=root/'build/loader_probe/optional_input_test.exe'
subprocess.run(['gcc','-O2','-Wall','-Wextra','-Werror','-I',str(root/'src'),
    str(root/'tests/optional_input_test.c'),str(root/'src/optional_input.c'),'-o',str(parser_test)],check=True)
subprocess.run([str(parser_test)],check=True)
