"""Run the actual ARM/NEON implementations against the pinned local S3E.
The original executable is local test input and is never exported."""
from pathlib import Path
import sys,struct,hashlib,random,subprocess,re
root=Path(__file__).resolve().parents[1];sys.path.insert(0,str(root/'build/python_deps'))
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_ARM
from unicorn.arm_const import *
from sdk import softfp_sdk
sdk,gcc=softfp_sdk();bin=sdk/'bin';out=root/'build/s3e_oracle';out.mkdir(exist_ok=True)
b=(root/'analysis/s3e-unpacked.bin').read_bytes();assert hashlib.sha256(b).hexdigest()=='66b4987fbc419be8b4c91e0d0ee1f57fd8cb40771e92ee7c38658b799fb5e5fd';b=b[0x24d0c:]
subprocess.run([str(gcc),'-O2','-Wall','-Wextra','-Werror','-mthumb','-mfpu=neon','-mfloat-abi=softfp','-c',str(root/'src/s3e_math.c'),'-o',str(out/'math.o')],check=True)
subprocess.run([str(bin/'arm-vita-eabi-ld.exe'),'-Ttext=0x20000000','-e','rdg_q12_transform',str(out/'math.o'),'-o',str(out/'math.elf')],check=True)
subprocess.run([str(bin/'arm-vita-eabi-objcopy.exe'),'-O','binary','-j','.text',str(out/'math.elf'),str(out/'math.bin')],check=True)
nm=subprocess.check_output([str(bin/'arm-vita-eabi-nm.exe'),'-n',str(out/'math.elf')],text=True);symbols={name:int(addr,16) for addr,name in re.findall(r'^([0-9a-fA-F]+) [Tt] (rdg_\w+)$',nm,re.M)}
u=Uc(UC_ARCH_ARM,UC_MODE_ARM)
for a,n in [(0x10000000,0x200000),(0x20000000,0x10000),(0x30000000,0x1000),(0x40000000,0x10000)]:u.mem_map(a,n)
u.mem_write(0x10000000,b);u.mem_write(0x20000000,(out/'math.bin').read_bytes());u.reg_write(UC_ARM_REG_C1_C0_2,0xf00000);u.reg_write(UC_ARM_REG_FPEXC,0x40000000)
stop=0x30000000;sp=0x4000f000;regs=[UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3];A=0x40000100;B=A+0x100;D=B+0x100
rng=random.Random(43719)
def bits(x):return x&0xffffffff
def pack(x):return struct.pack('<'+'I'*len(x),*map(bits,x))
def call(addr,argv,thumb=True):
 for r,v in zip(regs,argv):u.reg_write(r,bits(v))
 u.reg_write(UC_ARM_REG_SP,sp);u.reg_write(UC_ARM_REG_LR,stop);u.emu_start(addr|int(thumb),stop,count=50000,timeout=0)
 assert u.reg_read(UC_ARM_REG_PC)==stop,(hex(addr),hex(u.reg_read(UC_ARM_REG_PC)))
 assert u.reg_read(UC_ARM_REG_SP)==sp
 return tuple(u.reg_read(r) for r in regs[:2])
edge=[-2147483648,-2147483647,-1000000,-32769,-32768,-32767,-4096,-1,0,1,4096,32767,32768,32769,1000000,2147483647]
def sample(n,k):
 if k%4==0:return [rng.choice(edge) for i in range(n)]
 limit=[32768,2**31,32768,2**20][k%4];return [rng.randrange(-limit,limit) for i in range(n)]
for name,off,argc,alen in [('transform',0x4648,3,12),('scale',0x4828,3,3),('add',0x46c0,3,3),('sub',0xd8c,3,3),('dot',0x46e4,2,3),('cross',0x4700,3,3)]:
 for k in range(1200):
  a=sample(alen,k);b=sample(3,k);d=[D,A,B][k%3];argv=[A,B] if name=='dot' else [d,A,b[0] if name=='scale' else B];res=[]
  for addr in [0x10000000+off,symbols['rdg_q12_'+name]]:
   u.mem_write(A,pack(a)+b'\xab'*16);u.mem_write(B,pack(b)+b'\xcd'*16);u.mem_write(D,b'\x11'*32)
   r=call(addr,argv);res.append((r[0],bytes(u.mem_read(d,28)) if name!='dot' else b''))
  assert res[0]==res[1],(name,k,a,b,res)
 print(name,'1200 exact ARM comparisons',flush=True)
for k in range(5000):
 a=rng.getrandbits(64);b=rng.getrandbits(64);args=[a,a>>32,b,b>>32]
 assert call(0x10000000+0xabc6c,args,False)==call(symbols['rdg_mul64'],args),(a,b)
print('mul64 5000 exact ARM comparisons',flush=True)


for name,off,n,nb in [('quat_mul',0x160e8,4,4),('rotate',0x161ec,4,3)]:
 for k in range(1200):
  a=sample(n,k);b=sample(nb,k);d=[D,A,B][k%3];res=[]
  for addr in [0x10000000+off,symbols['rdg_q30_'+name]]:
   u.mem_write(A,pack(a)+b'\xab'*16);u.mem_write(B,pack(b)+b'\xcd'*16);u.mem_write(D,b'\x11'*32)
   r=call(addr,[d,A,B]);res.append((r[0],bytes(u.mem_read(d,28))))
  assert res[0]==res[1],(name,k,a,b,res)
 print(name,'1200 exact ARM comparisons',flush=True)
