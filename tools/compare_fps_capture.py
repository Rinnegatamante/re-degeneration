"""Capture comparable PSVshell FPS-overlay samples for the original or rebuilt eboot.
Only captures our named, exact host0 process. No patching or clock adjustment.
"""
from pathlib import Path
import argparse,subprocess,re,time,json
import cv2,numpy as np
ROOT=Path(__file__).resolve().parents[1]
MODES={'original':('REDG00001','reference_stage'),'ours':('RDGPRB001','loader_probe'),'experimental':('RDGPRB001','perf_stage')}
p=argparse.ArgumentParser(description=__doc__);p.add_argument('mode',choices=MODES);p.add_argument('--tag',default='menu');p.add_argument('--count',type=int,default=12);p.add_argument('--interval',type=float,default=.75);a=p.parse_args()
if not re.fullmatch(r'[a-zA-Z0-9_-]+',a.tag):p.error('Invalid tag')
title,stage=MODES[a.mode];expected='host0:'+str(ROOT/'build'/stage/'eboot.bin').replace('\\','/')
out=ROOT/'build/compare-dec10'/a.mode/a.tag;out.mkdir(parents=True,exist_ok=True)
def require_title():
 text=subprocess.check_output(['psp2ctrl','plist'],text=True,errors='replace')
 rows=re.findall(r'^\s*(0x[0-9a-f]+)\s+0x[0-9a-f]+\s+(\S+)\s+(.+?)\s*$',text,re.I|re.M)
 if len(rows)!=2 or not any(name==title and path.casefold()==expected.casefold() for _,name,path in rows):raise RuntimeError('Expected exclusive comparison process is not running: '+text)
 return next(pid for pid,name,path in rows if name==title and path.casefold()==expected.casefold())
shots=[];start=time.monotonic();pid=require_title()
for i in range(a.count):
 if require_title()!=pid:raise RuntimeError('Target process changed')
 begin=time.monotonic();f=out/f'{i:03d}.png'
 subprocess.run(['psp2ctrl','screenshot','app',str(f)],check=True,stdout=subprocess.DEVNULL)
 im=cv2.imread(str(f));assert im is not None
 shots.append({'file':f.name,'seconds':round(begin-start,3),'capture_seconds':round(time.monotonic()-begin,3)})
 print(a.mode,a.tag,i,shots[-1]['seconds'],flush=True)
 if i+1<a.count:time.sleep(a.interval)
(out/'samples.json').write_text(json.dumps(shots,indent=2))
rows=[]
for i,s in enumerate(shots):
 im=cv2.imread(str(out/s['file']));h,w=im.shape[:2];thumb=cv2.resize(im,(360,204),interpolation=cv2.INTER_AREA)
 crop=im[:round(75*h/544),:round(325*w/960)];crop=cv2.resize(crop,(650,150),interpolation=cv2.INTER_NEAREST)
 row=np.zeros((225,1010,3),np.uint8);row[21:225,:360]=thumb;row[30:180,360:1010]=crop
 cv2.putText(row,f'{a.mode} {i} t={s["seconds"]:.1f}s',(8,16),cv2.FONT_HERSHEY_SIMPLEX,.5,(255,255,255),1,cv2.LINE_AA);rows.append(row)
cv2.imwrite(str(out/'contact.png'),np.vstack(rows));print(out/'contact.png',flush=True)
