"""Local Lua 5.1 integral-number fixtures for the pinned game's script VM.

The retail game omits the source parser; use the exact bytecode ABI found
in the user-supplied story groups. No game code or assets are embedded.
"""
import struct
import argparse
import json
from pathlib import Path

HEADER=b"\x1bLua\x51\0\1\4\4\4\4\1"
OP="MOVE LOADK LOADBOOL LOADNIL GETUPVAL GETGLOBAL GETTABLE SETGLOBAL SETUPVAL SETTABLE NEWTABLE SELF ADD SUB MUL DIV MOD POW UNM NOT LEN CONCAT JMP EQ LT LE TEST TESTSET CALL TAILCALL RETURN FORLOOP FORPREP TFORLOOP SETLIST CLOSE CLOSURE VARARG".split()
def I(n):return struct.pack("<I",n)
def string(s):
    b=s.encode("ascii")+b"\0"
    return I(len(b))+b
def abc(op,a,b,c):return I(OP.index(op)|(a<<6)|(c<<14)|(b<<23))
def abx(op,a,bx):return I(OP.index(op)|(a<<6)|(bx<<14))

def chunk(calls):
    constants=[];code=[];slots=2
    def k(value):
        if value not in constants:constants.append(value)
        return constants.index(value)
    for i,call in enumerate(calls):
        namespace,method,*args=call
        code.extend([abx("GETGLOBAL",0,k(namespace)),abc("GETTABLE",0,0,256+k(method))])
        for r,v in enumerate(args,1):
            if isinstance(v,list) and len(v)==2:
                code.extend([abx("GETGLOBAL",r,k(v[0])),abc("GETTABLE",r,r,256+k(v[1]))])
            else:code.append(abx("LOADK",r,k(v)))
        code.append(abc("CALL",0,len(args)+1,2 if i==len(calls)-1 else 1))
        slots=max(slots,len(args)+1)
    code.append(abc("RETURN",0,2,0))
    data=HEADER+I(0)+I(0)+I(0)+bytes([0,0,2,slots])+I(len(code))+b"".join(code)+I(len(constants))
    for v in constants:
        if type(v) is str:data+=b"\4"+string(v)
        elif type(v) is int:data+=b"\3"+struct.pack("<i",v)
        else:raise ValueError(v)
    return data+I(0)*4

def inspect(data):
    p=data.index(HEADER)+len(HEADER)
    def u32():
        nonlocal p
        a=struct.unpack_from("<I",data,p)[0];p+=4;return a
    def st():
        nonlocal p
        n=u32();s=data[p:p+n];p+=n
        return s.rstrip(b"\0").decode("ascii","replace")
    def proto(path):
        nonlocal p
        name=st();first,last=u32(),u32()
        nups,nparam,vararg,stack=data[p:p+4];p+=4
        code=[u32() for _ in range(u32())];ks=[]
        for _ in range(u32()):
            t=data[p];p+=1
            if t==0:ks.append(None)
            elif t==1:ks.append(bool(data[p]));p+=1
            elif t==3:
                ks.append(struct.unpack_from("<i",data,p)[0]);p+=4
            elif t==4:ks.append(st())
            else:raise ValueError((p,t))
        children=u32()
        interesting={"SetCurrentMission","SetCurrentSubMission","CheckpointSave","SetAllowAutoSaves","SpawnEnemy","Load","TyrantBattle","Boss_Battle3","ChapterSave","SetStartingHealth","SetTracker","GetCurrentMission","GetCurrentSubMission"}
        if any(isinstance(v,str) and v in interesting for v in ks):
            print("PROTO",path,first,last,"constants",ks)
            rk=lambda v: repr(ks[v-256]) if v>=256 else "R"+str(v)
            for pc,w in enumerate(code):
                op=OP[w&63];a=(w>>6)&255;b=(w>>23)&511;c=(w>>14)&511;bx=w>>14
                if op in ("GETGLOBAL","SETGLOBAL","LOADK"):
                    arg=f"R{a} {ks[bx]!r}"
                elif op in ("GETTABLE","SELF","SETTABLE","EQ","LT","LE"):
                    arg=f"{a} {rk(b)} {rk(c)}"
                elif op in ("JMP","FORLOOP","FORPREP"):
                    arg=f"{a} ->{pc+1+bx-131071}"
                else:arg=f"{a} {b} {c}"
                print(f"{pc:04} {op:10} {arg}")
        for i in range(children):proto(path+"/"+str(i))
        line_count=u32()
        p+=4*line_count
        for _ in range(u32()):st();u32();u32()
        for _ in range(u32()):st()
    proto("root")

def main():
    p=argparse.ArgumentParser()
    p.add_argument("--inspect",type=Path)
    p.add_argument("--out",type=Path)
    p.add_argument("--serial",type=int,default=1)
    p.add_argument("--calls",type=str)
    a=p.parse_args()
    if a.inspect:inspect(a.inspect.read_bytes())
    else:
        calls=json.loads(a.calls)
        a.out.write_bytes(str(a.serial).encode("ascii")+chunk(calls))

if __name__=="__main__":main()
