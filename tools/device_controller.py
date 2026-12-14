"""Host-side devkit controller replay using the recorded CTRL v1 packet layout.
Always verify the intended title before sending events. No guest patch required.
"""
import argparse
import re
import struct
import subprocess
import time

def require_title(title):
    p=subprocess.check_output(['psp2ctrl','plist'],text=True,errors='replace')
    rows=[line for line in p.splitlines() if re.match(r'^\s*0x[0-9a-f]+\s+0x[0-9a-f]+\s+',line,re.I)]
    if len(rows)!=2 or not any(re.search(r'\b'+re.escape(title)+r'\s+host0:F:/Ubuntu/re-degeneration/',r) for r in rows):
        raise RuntimeError('Expected exclusive game process is not running: '+p)

def sequence_many(title,segments):
    require_title(title)
    data=bytearray(b'CTRL\x01\x00\x00\x00')
    i=0
    for buttons,seconds,lx,ly,rx,ry in [*segments,(0,.05,128,128,128,128)]:
        frames=max(2,int(seconds*60+.5))
        axes=(lx,ly,rx,ry)
        for _ in range(frames):
            data+=struct.pack('<IIQIIII8B',40,i+1,i*16667,0,0,16,buttons,*axes,*axes)
            i+=1
    start=time.monotonic()
    r=subprocess.run(['psp2ctrl','playback'],input=data,capture_output=True,timeout=i/60+15)
    if r.returncode!=0:raise RuntimeError(str(r.stdout)+str(r.stderr))
    print('controller replay',title,segments,round(time.monotonic()-start,2),flush=True)

def sequence(title,buttons=0,seconds=.15,lx=128,ly=128,rx=128,ry=128):
    sequence_many(title,[(buttons,seconds,lx,ly,rx,ry)])

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('title');p.add_argument('buttons',type=lambda x:int(x,0));p.add_argument('--seconds',type=float,default=.15);p.add_argument('--lx',type=int,default=128);p.add_argument('--ly',type=int,default=128);p.add_argument('--rx',type=int,default=128);p.add_argument('--ry',type=int,default=128);a=p.parse_args()
    if not 0<=a.buttons<=0xffff or not .03<=a.seconds<=30 or any(not 0<=x<=255 for x in (a.lx,a.ly,a.rx,a.ry)):p.error('invalid controller event')
    sequence(a.title,a.buttons,a.seconds,a.lx,a.ly,a.rx,a.ry)
