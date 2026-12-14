"""Exercise every physical button against representative, observed HUD layouts.

Run the pinned original controller and the rebuilt controller on identical
inputs. This is separate from the small deterministic baseline oracle so
new failures cannot be hidden by reducing the baseline coverage.
"""
import ctypes as C
import struct
import sys

import test_controller_oracle as t

h=t.h
N=t.N
layouts={
    "title": [h(4,i,125,176+55*i,710,55) for i in range(5)]+[h(2,5,-6,488,62,62)],
    "cutscene": [h(1,15,879,9,72,72)],
    "communications": [h(2,5,-12,462,99,94),h(2,4,873,462,99,94)],
    "play": [h(1,0,859,334,80,80),h(1,3,786,428,80,80),h(1,15,0,0,64,64)],
    "aim": [h(1,0,859,334,80,80),h(1,3,786,428,80,80),h(1,16,859,228,80,80),h(1,15,0,0,64,64)],
    "map": [h(2,2,-12,-12,99,94),h(2,3,873,-12,99,94),h(2,5,-12,462,99,94),
            h(2,0,873,188,99,94),h(2,1,873,262,99,94)],
    "empty": [],
}
controls={
    "start":t.p(8),"up":t.p(16),"down":t.p(64),"left":t.p(128),"right":t.p(32),
    "l":t.p(0x500),"r":t.p(0x200),"triangle":t.p(0x1000),
    "circle":t.p(0x2000),"cross":t.p(0x4000),"square":t.p(0x8000),
    "r-cross":t.p(0x4200),"up-left":t.p(0x90),
    "up-down":t.p(0x50),"left-right":t.p(0xa0),
    "left-stick-up":t.p(ly=0),"left-stick-right":t.p(lx=255),
    "right-stick-down":t.p(ry=255),
}

def run(steps):
    t.keypad_mode=0;t.setup_optional([])
    t.focus_state=(0,0,0,0);t.got_focus[:]=[0]*4
    for ms,pad,hud,ready,drawn in steps:
        t.now=t.epoch+ms*1000;t.pad=pad;t.hud=hud;t.ready=ready;t.drawn=drawn
        t.trace.clear();t.got.clear()
        t.u.mem_write(t.hptr,b"".join(struct.pack("<Bb4h",*v) for v in hud))
        t.u.mem_write(t.dptr,b"".join(struct.pack("<Bxhh",*v) for v in drawn))
        t.call(0x8101a804,[t.motion|1,t.key|1])
        ha=(t.Hud*len(hud))(*(t.Hud(0,x,y,w,hh,k,c) for k,c,x,y,w,hh in hud))
        da=(t.Draw*len(drawn))(*(t.Draw(x,y,k) for k,x,y in drawn))
        t.dll.rdg_controller_tick(t.s,C.byref(t.Pad(*pad)),ready,ha,len(hud),da,len(drawn),
                                    t.now,t.script_motion,t.foc,None)
        if t.trace!=t.got or t.focus_state!=tuple(t.got_focus):
            return (ms,list(t.trace),list(t.got),t.focus_state,tuple(t.got_focus))
    return None

cases={}
for layout,hud in layouts.items():
    for name,pad in controls.items():
        cases[layout+"/"+name]=t.frames([(0,N),(16,pad),(32,pad),(96,pad),(224,pad),
                                        (384,pad),(416,N),(512,N),(720,N)],hud)
for name,pad in controls.items():
    cases["fallback/"+name]=t.frames([(0,N),(16,pad),(32,pad),(96,pad),(224,pad),
                                     (384,pad),(416,N),(512,N),(720,N)],[],0,
                                     [(1,900,268),(4,826,467),(6,32,30)])
cases["aim/live-hud-change"]=[
    (0,N,layouts["play"],1,()),(16,t.p(0x200),layouts["play"],1,()),
    (120,t.p(0x200),layouts["aim"],1,()),(136,t.p(0x4200),layouts["aim"],1,()),
    (224,t.p(0x4200),layouts["aim"],1,()),(256,t.p(0x200),layouts["aim"],1,()),
    (272,N,layouts["aim"],1,()),(384,N,layouts["play"],1,()),(480,N,layouts["play"],1,()),
]
cases["menu/live-hud-change"]=[
    (0,N,layouts["title"],1,()),(16,t.p(64),layouts["title"],1,()),
    (32,N,layouts["title"],1,()),(48,t.p(0x4000),layouts["title"],1,()),
    (160,N,[h(4,0,96,249,768,60),h(4,1,96,309,768,60)],1,()),
    (176,t.p(64),[h(4,0,96,249,768,60),h(4,1,96,309,768,60)],1,()),
    (288,N,layouts["play"],1,()),
]
failed=[]
for name,steps in cases.items():
    diff=run(steps)
    if diff is not None:
        failed.append(name)
        print("DIFF",name,diff,flush=True)
print("Controller matrix:",len(cases)-len(failed),"/",len(cases),"exact traces",flush=True)
if failed:sys.exit(1)
