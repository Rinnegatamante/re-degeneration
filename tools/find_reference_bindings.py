"""Find name/address tables in the local reference; report candidates, not proof."""
import json
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
A = ROOT / "analysis"
guest = json.loads((A/"guest_inventory.json").read_text())
inv = json.loads((A/"inventory.json").read_text())
segments = [(int(s["va"],16),(A/f"segment{s['index']}.bin").read_bytes(),s)
            for s in inv["segments"] if s["type"]=="0x1"]
names = {}
for name in guest["undefined"]:
    needle = name.encode("ascii")+b"\0"
    for base,data,_ in segments:
        start = 0
        while (at := data.find(needle,start)) >= 0:
            names[base+at] = name
            start = at+1

def target_kind(pointer):
    for base,_,s in segments:
        if base <= (pointer & ~1) < base+s["memsz"]:
            return "RX" if s["flags"]&1 else "RW/BSS"
    return None

rows = []
for base,data,_ in segments:
    for off in range(0,len(data)-7,4):
        np,pointer = struct.unpack_from("<II",data,off)
        name = names.get(np)
        kind = target_kind(pointer)
        if name is None or kind is None:
            continue
        if kind != "RX" and guest["undefined"][name]["type"] != "STT_OBJECT":
            continue
        rows.append(dict(name=name,entry=base+off,name_address=np,
                         target=pointer,target_kind=kind,
                         required=name in guest["required"]))
runs = []
for row in rows:
    if runs and row["entry"]==runs[-1][-1]["entry"]+8:
        runs[-1].append(row)
    else:
        runs.append([row])
ranked = sorted(runs,key=len,reverse=True)
report = dict(candidates=rows,runs=ranked)
(A/"reference_bindings.json").write_text(json.dumps(report,indent=2)+"\n")
print("Candidate table entries:",len(rows))
for run in ranked[:8]:
    print(hex(run[0]["entry"]),len(run),"entries",run[0]["name"],"to",run[-1]["name"])
    print("  required:",sum(x["required"] for x in run))
