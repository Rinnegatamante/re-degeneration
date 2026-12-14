"""Recover ABI metadata from the pinned local guest and reference.

The generated report contains method signatures and addresses only.
It is a private analysis artifact, not Java or game source.
"""
import json
import re
import struct
import subprocess
import zipfile
import io
from pathlib import Path
from inspect_guest import get_apk, SO_SHA, sha

ROOT=Path(__file__).resolve().parents[1]
A=ROOT/"analysis"
def u32(b,p): return struct.unpack_from("<I",b,p)[0]
def cstr(b,p):
    if not 0 <= p < len(b): raise ValueError(f"Bad string {p:#x}")
    return b[p:b.index(b"\0",p)].decode("ascii")

def main():
    apk=get_apk(ROOT/"Game Files for PSVA.zip")
    with zipfile.ZipFile(io.BytesIO(apk)) as z:
        so=z.read("lib/armeabi/libjirobiodg.so")
        dex=z.read("classes.dex")
    assert sha(so)==SO_SHA
    classes=[]
    # Literal and 7-pair registration array used by the inspected JNI_OnLoad.
    table=u32(so,0x23978)
    for p in range(table,table+56,8):
        owner,methods=u32(so,p),u32(so,p+4)
        if not owner: break
        native=[]
        for q in range(methods,methods+12*256,12):
            name,signature,fn=u32(so,q),u32(so,q+4),u32(so,q+8)
            if not name: break
            native.append(dict(name=cstr(so,name),signature=cstr(so,signature),offset=hex(fn)))
        classes.append(dict(name=cstr(so,owner),natives=native))
    # Read DEX method IDs directly; no commercial code is exported.
    def dex_strings():
        count,off=struct.unpack_from("<II",dex,56)
        for i in range(count):
            p=u32(dex,off+4*i)
            while dex[p]&128: p+=1
            p+=1
            yield dex[p:dex.index(b"\0",p)].decode("utf-8","replace")
    strings=list(dex_strings())
    nt,ot=struct.unpack_from("<II",dex,64)
    types=[strings[u32(dex,ot+4*i)] for i in range(nt)]
    np,op=struct.unpack_from("<II",dex,72)
    protos=[]
    for i in range(np):
        _,ret,params=struct.unpack_from("<III",dex,op+12*i)
        args=[] if not params else [types[struct.unpack_from("<H",dex,params+4+2*j)[0]] for j in range(u32(dex,params))]
        protos.append("("+ "".join(args)+")"+types[ret])
    nm,om=struct.unpack_from("<II",dex,88)
    methods={}
    for i in range(nm):
        owner,proto,name=struct.unpack_from("<HHI",dex,om+8*i)
        methods.setdefault((types[owner][1:-1],strings[name]),set()).add(protos[proto])
    rx=(A/"segment0.bin").read_bytes()
    base=0x81000000
    callbacks=[]
    for p in range(0xa2938,0xa2c50,12):
        owner,name,fn=struct.unpack_from("<III",rx,p)
        owner,name=cstr(rx,owner-base),cstr(rx,name-base)
        callbacks.append(dict(owner=owner,name=name,address=hex(fn),
                              signatures=sorted(methods.get((owner,name),[]))))
    graphics=[]
    for p in range(0xa3f2c,0xa3f2c+58*8,8):
        name,fn=struct.unpack_from("<II",rx,p)
        graphics.append(dict(name=cstr(rx,name-base),address=hex(fn)))
    output=dict(native_classes=classes,java_callbacks=callbacks,graphics=graphics,
                dex_sha256=sha(dex))
    (A/"airplay_inventory.json").write_text(json.dumps(output,indent=2)+"\n")
    print("Native classes:",len(classes),"registered methods:",sum(len(c["natives"]) for c in classes))
    print("Java callbacks:",len(callbacks),"matched DEX signatures:",sum(bool(c["signatures"]) for c in callbacks))
    print("Graphics entries:",len(graphics))

if __name__=="__main__": main()
