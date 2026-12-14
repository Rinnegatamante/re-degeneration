"""A/B S3E direct replacements with identical frame profiler settings.
The marker is owned only for this run and the game is closed between modes.
"""
from pathlib import Path
import subprocess,time,re,sys
from device_controller import sequence
root=Path(__file__).resolve().parents[1];out=root/'build/loader_probe';title='RDGPRB001';path='host0:F:/Ubuntu/re-degeneration/build/perf_stage/eboot.bin';remote='ux0:data/redegeneration/rdg_perf_flags.txt';marker=out/'rdg_perf_flags.txt'
def ctrl(*args):return subprocess.check_output(['psp2ctrl',*map(str,args)],text=True,errors='replace')
def rows():return re.findall(r'^\s*(0x[0-9a-f]+)\s+0x[0-9a-f]+\s+(\S+)\s+(.+?)\s*$',ctrl('plist'),re.I|re.M)
def close_ours():
 for pid,name,p in rows():
  if name==title and p==path:ctrl('pkill',pid)
def read_log(p):
 if not p.exists():return ''
 b=p.read_bytes();return b.decode('utf-16' if b.startswith((b'\xff\xfe',b'\xfe\xff')) else 'utf8',errors='replace')
def stable(text):
 result=[]
 for l in text.splitlines():
  if 'RDG PERF: ab=' not in l:continue
  d={k:int(v) for k,v in re.findall(r'\b(\w+)=(\d+)\b',l)}
  if d.get('draw')==9120 and 322000<=d.get('idx',0)<=325000:result.append(d)
 return result
if 'rdg_perf_flags.txt' in ctrl('ls','ux0:data/redegeneration/'):raise RuntimeError('existing marker: do not overwrite')
try:
 for mode in [9,137]:
  until=time.monotonic()+120
  while not (len(rows())==1 and rows()[0][1]=='SceShell'):
   if time.monotonic()>until:raise RuntimeError('shared devkit busy')
   time.sleep(1)
  marker.write_text(str(mode)+'\n');print(ctrl('cp',marker,remote),flush=True)
  log=out/('dec9-s3e-direct-%d.log'%mode)
  if log.exists():raise RuntimeError('log already exists: '+str(log))
  with (out/('dec9-s3e-direct-%d-run.log'%mode)).open('wb') as f:
   proc=subprocess.Popen(['powershell','-NoProfile','-ExecutionPolicy','Bypass','-File',str(root/'tools/run_probe.ps1'),'-PerfTest','-LogName',log.name,'-WaitSeconds','120','-RunSeconds','95'],cwd=root,stdout=f,stderr=subprocess.STDOUT)
   start=time.monotonic();last=0
   try:
    while proc.poll() is None and time.monotonic()-start<100:
     s=read_log(log);wins=stable(s)
     if len(wins)>=5:break
     if not wins and 'REDEGEN GL: frame 360' in s and time.monotonic()-last>4:
      if any(n==title and p==path for _,n,p in rows()):sequence(title,8,.13);last=time.monotonic()
     time.sleep(1)
   finally:
    close_ours()
    try:proc.wait(timeout=15)
    except subprocess.TimeoutExpired:proc.terminate();proc.wait(timeout=5)
   s=read_log(log);wins=stable(s);print('MODE',mode,'windows',len(wins),'frames',sum(d['n'] for d in wins),'ms',sum(d['us'] for d in wins)/max(1,sum(d['n'] for d in wins))/1000,flush=True)
   print([l for l in s.splitlines() if 'RDG S3E DIRECT:' in l or 'RDG PERF: flags=' in l],flush=True)
   if len(wins)<3:raise RuntimeError('insufficient comparable windows')
finally:
 close_ours()
 if 'rdg_perf_flags.txt' in ctrl('ls','ux0:data/redegeneration/'):print(ctrl('rm',remote),flush=True)
 print(ctrl('plist'),flush=True)
