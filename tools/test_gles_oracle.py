"""Differential execution of the pinned GL color and atlas draw wrappers.
External GL calls are recorded/stubbed; no guest assets leave the local project.
"""
import ctypes as C,sys,struct,subprocess,hashlib,random,json
from pathlib import Path
root=Path(__file__).resolve().parents[1];sys.path.insert(0,str(root/'build/python_deps'))
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_ARM,UC_HOOK_CODE
from unicorn.arm_const import *
b=(root/'analysis/segment0.bin').read_bytes();rw=(root/'analysis/segment1.bin').read_bytes()
inv=json.loads((root/'analysis/inventory.json').read_text())
assert inv['vpk_sha256']=='a8d20b47b482ddb4b55eaed3c327dae57379c6a84a88e866932b397e3e331598'
for raw,seg in zip((b,rw),inv['segments']):assert hashlib.sha256(raw).hexdigest()==seg['sha256']
u=Uc(UC_ARCH_ARM,UC_MODE_ARM)
for a,n in [(0x81000000,0xc0000),(0x810d0000,0x250000),(0x10000000,0x200000),(0x20000000,0x10000)]:u.mem_map(a,n)
u.mem_write(0x81000000,b);u.mem_write(0x810d0000,rw)
u.reg_write(UC_ARM_REG_C1_C0_2,0xf00000);u.reg_write(UC_ARM_REG_FPEXC,0x40000000)
stop=0x20000000;sp=0x2000f000;regs=[UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3]
color=[]
def ret(v=0):
 u.reg_write(regs[0],v&0xffffffff);u.reg_write(UC_ARM_REG_PC,u.reg_read(UC_ARM_REG_LR))
def hook(cpu,addr,n,_):
 r=[u.reg_read(x) for x in regs]
 if addr==0x81030918:color[:]=r;ret()
 elif addr==0x810398e8:u.mem_write(r[1],b'\0'*4);ret()
 elif addr==0x8108b3a8:
  x,y=struct.unpack('<ii',struct.pack('<II',r[0],r[1]));ret(int(x/y) if y else 0)
 else:ret()
for a in [0x8100c8ac,0x81030918,0x81028630,0x810398e8,0x8108b3a8]:u.hook_add(UC_HOOK_CODE,hook,begin=a,end=a)
def call(a,args):
 for r,v in zip(regs,args):u.reg_write(r,v&0xffffffff)
 u.reg_write(UC_ARM_REG_SP,sp);u.reg_write(UC_ARM_REG_LR,stop|1);u.emu_start(a|1,stop,count=1000000,timeout=5000000)
 assert u.reg_read(UC_ARM_REG_PC)==stop
lib=root/'build/loader_probe/gles_test.dll'
subprocess.run(['gcc','-O2','-shared','-Wall','-Wextra','-Werror',str(root/'src/gles_compat.c'),'-o',str(lib)],check=True)
dll=C.CDLL(str(lib));dll.rdg_guest_color.argtypes=[C.POINTER(C.c_float)]
rng=random.Random(1234);colors=[(r,g,b,.6) for r in [0,.079,.08,.081,.4] for g in [0,.079,.08,.081,.4] for b in [0,.149,.15,.151,.3,.625,.8,1]]
colors += [tuple(rng.uniform(-.1,1.1) for _ in range(4)) for i in range(200)]
for c in colors:
 inp=struct.pack('<4f',*c);call(0x81009c68,struct.unpack('<4I',inp));out=(C.c_float*4).from_buffer_copy(inp);dll.rdg_guest_color(out);assert bytes(out)==struct.pack('<4I',*color),(c,list(out),color)
print('color exact',len(colors),'cases')
class Prompt(C.Structure):_fields_=[('x',C.c_int16),('y',C.c_int16),('icon',C.c_uint8)]
dll.rdg_draw_prompts.argtypes=[C.c_uint,C.c_void_p,C.c_size_t,C.c_void_p,C.c_size_t,C.c_void_p,C.c_size_t,C.POINTER(Prompt),C.c_size_t];dll.rdg_draw_prompts.restype=C.c_size_t
# Bypass original draw dispatch and debug prints, not classifier instructions.
def write(a,v):u.mem_write(a,struct.pack('<I',v&0xffffffff))
write(0x810d00f4,11);write(0x810d00f0,11);write(0x810d00f8,0);write(0x810e4f5c,1);write(0x810e4f60,0)
vp,uvp,ip=0x10000000,0x10010000,0x10020000
for a,v in [(0x810e4f38,vp),(0x810e4f3c,0x140c),(0x810e4f40,2),(0x810e4f44,0),(0x810e4f20,uvp),(0x810e4f24,0x1402),(0x810e4f28,2),(0x810e4f2c,0)]:write(a,v)
fixtures=[]
for row in range(4):
 for col in range(8):
  for w,h in [(8,8),(80,94),(160,160),(7,80),(80,161)]:fixtures.append([(row,col,100.25,200.5,w,h)])
fixtures.extend([[(r,c,100+c*80,50+r*100,64,80) for r in range(4) for c in range(8)],[(0,0,-12,462,99,94),(3,5,873,188,80,80)]])
for quads in fixtures:
 vs=[];ts=[];ix=[]
 for row,col,x,y,w,h in quads:
  k=len(vs)//2;ix.extend([k,k+1,k+2,k+2,k+1,k+3])
  for xx,yy in [(0,0),(1,0),(0,1),(1,1)]:
   vs.extend([int((x+xx*w)*65536),int((y+yy*h)*65536)]);ts.extend([(col+xx)*64,(row+yy)*64])
 v=struct.pack('<'+'i'*len(vs),*vs);t=struct.pack('<'+'h'*len(ts),*ts);ixb=struct.pack('<'+'H'*len(ix),*ix)
 for a,data in [(vp,v),(uvp,t),(ip,ixb)]:u.mem_write(a,data)
 write(0x810e4f64,0);call(0x81009214,[4,len(ix),0x1403,ip]);n=struct.unpack('<I',u.mem_read(0x810e4f64,4))[0]
 ref=[(x,y,k) for k,x,y in struct.iter_unpack('<Bxhh',u.mem_read(0x810e4f68,n*6))]
 result=(Prompt*24)();n=dll.rdg_draw_prompts(4,ixb,len(ix),v,8,t,4,result,24);got=[(p.x,p.y,p.icon) for p in result[:n]]
 assert ref==got,(quads,ref,got)
print('draw classifier exact',len(fixtures),'cases')

# Clear policy oracle: stub the state-save/restore and native draw calls,
# and record the actual color/depth masks chosen by the reference.
clear_trace=[]
def clear_hook(cpu,addr,n,_):
 r=[u.reg_read(x) for x in regs]
 if addr==0x8100c584:ret(0);return
 if addr==0x8101f128:clear_trace.append(('rgba',tuple(r)))
 if addr==0x810413d0:clear_trace.append(('depth',r[0]))
 if addr==0x81031130:clear_trace.append(('draw',r[0]))
 ret()
for a in [0x8100c584,0x8100c5b4,0x8100a1cc,0x8100a2a0,0x8101f128,0x810413d0,0x8103f038,0x8104127c,0x8103ef20,0x81031130,0x8102f498,0x8103114c]:
 u.hook_add(UC_HOOK_CODE,clear_hook,begin=a,end=a)
dll.rdg_clear_plan.argtypes=[C.c_uint,C.c_uint,C.POINTER(C.c_int)];dll.rdg_clear_plan.restype=C.c_uint
clear_count=0
for mask in [0,0x100,0x400,0x500,0x4000,0x4100,0x4400,0x4500]:
 for rgba in range(16):
  u.mem_write(0x810d0118,bytes((rgba>>i)&1 for i in range(4)))
  clear_trace.clear();call(0x8100a818,[mask]);partial=C.c_int();got=dll.rdg_clear_plan(mask,rgba,C.byref(partial))
  draw=any(k=='draw' for k,v in clear_trace)
  masks=[v for k,v in clear_trace if k=='rgba'];depths=[v for k,v in clear_trace if k=='depth']
  ref_rgba=sum(bool(v)<<i for i,v in enumerate(masks[-1])) if draw else 0
  ref=(0x4000 if ref_rgba else 0)|(0x100 if draw and depths and depths[-1] else 0)
  assert ref==got,(hex(mask),rgba,clear_trace,hex(got))
  assert bool(partial.value)==bool(ref_rgba and ref_rgba!=15)
  clear_count+=1
print('clear mask policy exact',clear_count,'cases')

# Execute the original packed-color hierarchy traversal, with synthetic
# guest objects and matching vtables. No game asset is needed.
def stop_branch(cpu,addr,n,_):u.reg_write(UC_ARM_REG_PC,stop)
u.hook_add(UC_HOOK_CODE,stop_branch,begin=0x81008898,end=0x81008898)
base=0x10000000;root_obj=base+0x30000;children=root_obj+0x100;branch=root_obj+0x200;group=root_obj+0x300;items=root_obj+0x400;item=root_obj+0x500
state=0x810e49e4
for a,v in [(base+0x480,root_obj),(root_obj+8,children),(root_obj+12,6),(children+20,branch),(branch+0x1c,group),(group,base+0x14e998),(group+0xa0,items),(group+0xa4,1),(items,item),(item,base+0x14c980),(state+0x510,base+0x200000),(state+0x518,base)]:write(a,v)
dll.rdg_menu_color_pair.argtypes=[C.POINTER(C.c_uint32),C.POINTER(C.c_uint32)]
menu_cases=0
for normal in [0xff000000,0xffffffff,0,0xff0060c0]:
 for highlight in [0xffc80000,0xff00d8ff,0,0xffffffff]:
  write(item+0x58,normal);write(item+0x5c,highlight);write(state+0x524,29)
  u.reg_write(UC_ARM_REG_R4,state);call(0x810088e8,[(base-0x4a171000)&0xffffffff,base]);ref=struct.unpack('<II',u.mem_read(item+0x58,8))
  a=C.c_uint32(normal);b=C.c_uint32(highlight);changed=dll.rdg_menu_color_pair(C.byref(a),C.byref(b))
  assert ref==(a.value,b.value),(hex(normal),hex(highlight),ref,a.value,b.value)
  assert bool(changed)==(ref!=(normal,highlight))
  menu_cases+=1
print('packed menu colors exact',menu_cases,'cases')
