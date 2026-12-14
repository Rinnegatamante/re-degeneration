"""Read public Vita module-info and import tables at their linked addresses."""
import argparse
import collections
import csv
import json
import struct
import subprocess
from pathlib import Path
import yaml

ROOT = Path(__file__).resolve().parents[1]
A = ROOT / "analysis"

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--headers", type=Path, default=Path("F:/Ubuntu/vita-headers"))
    args = parser.parse_args()
    inventory = json.loads((A/"inventory.json").read_text())
    segments = [(int(s["va"],16),(A/f"segment{s['index']}.bin").read_bytes(),s)
                for s in inventory["segments"] if s["type"]=="0x1"]
    def read(addr,size):
        for base,data,s in segments:
            off=addr-base
            if 0<=off<=len(data) and size<=len(data)-off:
                return data[off:off+size]
        raise ValueError(f"Unmapped range {addr:#x}+{size:#x}")
    def u32(addr):
        return struct.unpack("<I",read(addr,4))[0]
    def string(addr):
        result=bytearray()
        for i in range(256):
            c=read(addr+i,1)
            if c==b"\x00":
                return result.decode("ascii")
            result.extend(c)
        raise ValueError("Unterminated library name")
    entry=int(inventory["entry"],16)
    segment=entry>>30
    base=segments[segment][0]
    info=base+(entry&0x3fffffff)
    fields=struct.unpack("<HH27sB15I",read(info,0x5c))
    attr,version,name,typ,gp,ex_start,ex_end,im_start,im_end,nid,tls,tls_size,tls_mem,start,stop,exidx1,exidx2,extab1,extab2=fields
    if not (0<=im_start<=im_end<=len(segments[segment][1])):
        raise ValueError("Invalid import table bounds")
    db=collections.defaultdict(set)
    for path in (args.headers/"db"/"360").glob("*.yml"):
        doc=yaml.safe_load(path.read_text(encoding="utf-8"))
        if not isinstance(doc,dict):
            continue
        for mod in (doc.get("modules") or {}).values():
            for library,lib in (mod.get("libraries") or {}).items():
                for kind in ("functions","variables"):
                    for sym,n in (lib.get(kind) or {}).items():
                        db[(lib["nid"],kind,n)].add(sym)
    imports=[]
    cursor=base+im_start
    while cursor<base+im_end:
        size,ver,flags,nf,nv,nt=struct.unpack("<6H",read(cursor,12))
        if cursor+size>base+im_end:
            raise ValueError("Import descriptor crosses end")
        if size==0x34:
            _,libnid,libname,_,fn,fe,vn,ve,tn,te=struct.unpack("<10I",read(cursor+12,40))
        elif size==0x24:
            libnid,libname,fn,fe,vn,ve=struct.unpack("<6I",read(cursor+12,24))
            tn=te=0
        else:
            raise ValueError(f"Unexpected import descriptor size {size:#x}")
        library=string(libname) if libname else f"lib_{libnid:08x}"
        for kind,count,ns,es in (("functions",nf,fn,fe),("variables",nv,vn,ve),("tls",nt,tn,te)):
            for i in range(count):
                sn=u32(ns+4*i)
                addr=u32(es+4*i)
                names=sorted(db[(libnid,kind,sn)])
                imports.append(dict(library=library,library_nid=f"0x{libnid:08x}",nid=f"0x{sn:08x}",
                    kind=kind,address=f"0x{addr&~1:08x}",thumb=bool(addr&1) if kind=="functions" else False,
                    names=names))
        cursor+=size
    if cursor!=base+im_end:
        raise ValueError("Import table length mismatch")
    start_addr=base+(start&~1)
    report=dict(module=name.split(b"\0",1)[0].decode("ascii"),
                module_info=hex(info),start=hex(start_addr),thumb=bool(start&1),
                import_count=len(imports),resolved=sum(len(i["names"])==1 for i in imports),
                libraries=len({i["library"] for i in imports}),imports=imports,
                nid_db_revision=subprocess.check_output(["git","-C",str(args.headers),"rev-parse","HEAD"],text=True).strip())
    (A/"imports.json").write_text(json.dumps(report,indent=2)+"\n")
    with (A/"import_seeds.tsv").open("w",newline="",encoding="utf-8") as f:
        writer=csv.writer(f,delimiter="\t",lineterminator="\n")
        writer.writerow([hex(start_addr),int(bool(start&1)),"module_start","entry"])
        for i in imports:
            name=i["names"][0] if len(i["names"])==1 else i["library"]+"_"+i["nid"]
            writer.writerow([i["address"],int(i["thumb"]),name,i["kind"]])
    print({k:v for k,v in report.items() if k!="imports"})
if __name__=="__main__":
    main()
