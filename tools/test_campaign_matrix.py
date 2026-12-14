"""Paired smoke tests of the 11 story entry points from the pinned game config.

The original startlevel marker changes the New Game spawn, not the mission
number. A successful entry is NOT evidence of a completed chapter. Raw
screenshots and logs are retained for review; there is no automatic PASS on
the basis of a running process alone.
"""
import argparse
import json
import subprocess
import sys
import time
from pathlib import Path

from test_optional_input_device import ROOT

# These are the level/spawn pairs in the supplied game's missionSkip variable.
CHAPTERS = (
    ("vip", "leonspawn"),
    ("planeEntrance", "leonspawn"),
    ("infirmary", "leonspawn"),
    ("vip", "M4_Restart"),
    ("vip", "M5_Restart_Point"),
    ("dutyfreeeast", "leonspawn"),
    ("dutyfreewest", "FromDutyfreeEastSpawn"),
    ("planecargo", "leonspawn"),
    ("Planeexit", "FromPlaneParkedSpawn"),
    ("generatortunnels", "leonspawn2"),
    ("warehouse", "leonspawn"),
)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--chapters", type=int, nargs="+", required=True)
    p.add_argument("--mode", choices=["original","ours","both"], default="both")
    p.add_argument("--save-from", type=Path, required=True)
    p.add_argument("--autotap", type=Path, required=True)
    p.add_argument("--map-template", type=Path, required=True)
    p.add_argument("--wait", type=int, default=180)
    a = p.parse_args()
    if not all(1 <= i <= len(CHAPTERS) for i in a.chapters):
        p.error("Chapter must be in 1..11")
    out = ROOT / "build" / ("campaign-matrix-" + time.strftime("%Y%m%d-%H%M%S"))
    out.mkdir(parents=True)
    # Menu and difficulty are selected by the marker. Give the original and
    # rebuilt startup different absolute times to finish, not different inputs.
    commands = "\n".join((
        "shot entry 58",
        "combo 0x2000:.15 0:1 0x2000:.15 0:1 0x2000:.15 0:1 0x2000:.15 0:1",
        "shot after-skip 1.5",
        f'mapcheck map-or-menu "{a.map_template.resolve().as_posix()}"',
        "save smoke-save", "close", "",
    ))
    report=[]
    for i in a.chapters:
        level,spawn=CHAPTERS[i-1]
        for mode in ("original","ours") if a.mode=="both" else (a.mode,):
            label=f"chapter{i:02d}-{level}"
            cmd=[sys.executable,"-u",str(ROOT/"tools/parity_session.py"),mode,
                 "--label",label,"--save-from",str(a.save_from.resolve()),
                 "--autotap",str(a.autotap.resolve()),"--startlevel",level,spawn,
                 "--max-run","150","--wait",str(a.wait)]
            print("CASE",i,mode,level,spawn,flush=True)
            run=subprocess.run(cmd,input=commands,capture_output=True,text=True,errors="replace")
            log=out/f"{i:02d}-{mode}.log"
            log.write_text(run.stdout+"\n"+run.stderr,encoding="utf-8")
            print(run.stdout,flush=True)
            if run.returncode:
                print("CASE_INCOMPLETE",run.returncode,run.stderr[-600:],flush=True)
            lines=[s[4:] for s in run.stdout.splitlines() if s.startswith("RUN ")]
            report.append({"chapter":i,"mode":mode,"level":level,"spawn":spawn,
                           "returncode":run.returncode,"run":lines[-1] if lines else None})
            (out/"report.json").write_text(json.dumps(report,indent=2))
            if run.returncode and not lines:
                # Most commonly another agent holds the shared hardware.
                # Do not keep initiating writes after a failed acquisition.
                print("Matrix interrupted before launch; see log",flush=True)
                return


if __name__=="__main__":
    main()
