"""Replay the infirmary encounter on each eboot with screen-driven QTE input.

The route is the same native controller sequence used for the manual A/B.
The shake reaction is driven by the actual HUD prompt rather than host latency.
Every save is restored by parity_session, including newly created slots.
"""
import argparse
import json
import subprocess
import sys
import time
from pathlib import Path
from test_optional_input_device import ROOT


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--mode",choices=["original","ours","both"],default="both")
    p.add_argument("--save-from",type=Path,required=True)
    p.add_argument("--autotap",type=Path,required=True)
    p.add_argument("--qte-white",type=Path,required=True)
    p.add_argument("--qte-red",type=Path,required=True)
    p.add_argument("--gameplay-template",type=Path,required=True)
    p.add_argument("--wait",type=int,default=240)
    a=p.parse_args()
    out=ROOT/"build"/("combat-matrix-"+time.strftime("%Y%m%d-%H%M%S"))
    out.mkdir(parents=True)
    quote=lambda f:'"'+f.resolve().as_posix()+'"'
    commands="\n".join((
        "shot infirmary-start 58",
        "combo 0x200:.7 0x4200:.6 0x200:.4 0x4200:.6",
        "shot infirmary-fire .3",
        "pad 8 .15","shot infirmary-map .3",
        "pad 0x2000 .15","pad 0x2000 .15",
        "pad 0 3.0 128 0 128 128","shot infirmary-walk .4",
        "pad 0x500 .4","shot infirmary-knife .4",
        "pad 0x2000 .15","pad 0 1.5 128 0 128 128","shot box-near .2",
        "pad 0x500 .15","pad 0x4000 .3","shot box-knife .3",
        "pad 0x2000 .15","pad 0 .65 255 128 128 128",
        "shot turn-corridor .3","pad 0 3.5 128 0 128 128","shot hallway .3",
        "pad 0x2000 .2","shot hallway2 1","pad 0 3.0 128 0 128 128",
        "shot hallway3 .3","pad 8 .15","shot hallway-map .3",
        "pad 0x2000 .15","pad 0 .65 0 128 128 128","shot enemy-facing .2",
        "combo 0x200:.7 0x4200:1.6 0x200:.3","shot enemy-fire .2",
        "wait 1","pad 0 1.0 128 0 128 128",
        f"shakecheck qte {quote(a.qte_white)} {quote(a.qte_red)} {quote(a.gameplay_template)}",
        "combo 0x200:.7 0x4200:3.0 0x200:.3","shot after-qte-fire .3",
        "pad 8 .15","shot end-map .3","save combat-save","close","",
    ))
    report=[]
    for mode in ("original","ours") if a.mode=="both" else (a.mode,):
        cmd=[sys.executable,"-u",str(ROOT/"tools/parity_session.py"),mode,
             "--label","qte-controlled","--startlevel","infirmary","leonspawn",
             "--save-from",str(a.save_from.resolve()),"--autotap",str(a.autotap.resolve()),
             "--max-run","220","--wait",str(a.wait)]
        print("CASE",mode,flush=True)
        run=subprocess.run(cmd,input=commands,capture_output=True,text=True,errors="replace")
        (out/(mode+".log")).write_text(run.stdout+"\n"+run.stderr,encoding="utf-8")
        print(run.stdout,flush=True)
        if run.returncode:print("INCOMPLETE",run.returncode,run.stderr[-1000:],flush=True)
        paths=[s[4:] for s in run.stdout.splitlines() if s.startswith("RUN ")]
        report.append({"mode":mode,"returncode":run.returncode,
                       "qte_recovered":"QTE_RECOVERED" in run.stdout,
                       "run":paths[-1] if paths else None})
        (out/"report.json").write_text(json.dumps(report,indent=2))


if __name__=="__main__":
    main()
