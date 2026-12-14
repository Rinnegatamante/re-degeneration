"""Compare locally captured A/B evidence; never infer campaign completion.

The only excluded pixels are the top-left PSVshell overlay rectangle.
Animation/camera timing is not synchronized, so an image difference in an
animated scene is a review item rather than automatically a regression.
"""
import argparse
import hashlib
import json
import re
from pathlib import Path

import cv2
import numpy as np

ROOT=Path(__file__).resolve().parents[1]


def image_stats(a,b):
    a,b=cv2.imread(str(a)),cv2.imread(str(b))
    if a is None or b is None or a.shape!=b.shape or a.shape!=(544,960,3):
        return None
    mask=np.ones(a.shape[:2],dtype=bool)
    mask[:85,:330]=False
    d=np.abs(a.astype(np.int16)-b.astype(np.int16))[mask]
    return {"pixels":int(d.shape[0]),"exact":float(np.mean(d.max(1)==0)),
            "within5":float(np.mean(d.max(1)<=5)),"mae":float(d.mean()),
            "rmse":float(np.sqrt(np.mean(d.astype(float)**2)))}


def info(path):
    log=(path/"device.log").read_text(encoding="utf-8",errors="replace")
    saves=lambda directory:{f.name:hashlib.sha256(f.read_bytes()).hexdigest()
                            for f in directory.glob("savedata*.i3d")}
    return {"path":str(path.relative_to(ROOT)),
            "crash":"[coredump] start" in log.lower(),
            "jni_unimplemented":sorted(set(re.findall(r"Unimplemented Java method[^\r\n]+",log))),
            "missing_dynamic":sorted(set(re.findall(r"dlsym\([^,]+,\s*([^\)]+)\) -> missing",log))),
            "save_after":saves(path/"save-after"),
            "save_restored":saves(path/"save-restored")==saves(path/"save-before")}


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--out",type=Path,default=ROOT/"build/device-parity-report.json")
    a=p.parse_args()
    dirs={}
    for path in sorted((ROOT/"build/parity-device").glob("*")):
        m=re.fullmatch(r"\d{8}-\d{6}-(original|ours)-(.+)",path.name)
        if m and (path/"save-restored").is_dir():
            dirs.setdefault(m[2],{})[m[1]]=path
    report={}
    for label,pair in dirs.items():
        if set(pair)!={"original","ours"}:
            continue
        x,y=pair["original"],pair["ours"]
        row={"original":info(x),"ours":info(y),"screenshots":{}}
        row["missing_only_ours"]=sorted(set(row["ours"]["missing_dynamic"])-
                                        set(row["original"]["missing_dynamic"]))
        row["same_save_after"]=row["ours"]["save_after"]==row["original"]["save_after"]
        for f in sorted(x.glob("*.png")):
            g=y/f.name
            if g.is_file() and "-attempt" not in f.name:
                row["screenshots"][f.name]=image_stats(f,g)
        report[label]=row
        print(label,"crashes",row["original"]["crash"],row["ours"]["crash"],
              "same save",row["same_save_after"],"extra missing",row["missing_only_ours"])
        for name,value in row["screenshots"].items():
            if name in ("map-or-menu.png","infirmary-map.png","entry.png","after-skip.png") and value:
                print(" ",name,"exact",round(100*value["exact"],3),"MAE",round(value["mae"],4))
    a.out.parent.mkdir(parents=True,exist_ok=True)
    a.out.write_text(json.dumps(report,indent=2))


if __name__=="__main__":
    main()
