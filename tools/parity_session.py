"""Interactive, save-preserving hardware parity session for either eboot.

Commands on stdin: shot NAME [WAIT], pad BUTTONS [SECONDS [LX LY RX RY]],
combo BUTTONS:SECONDS..., mapcheck NAME TEMPLATE, wait SECONDS, save NAME,
close.  Use the same user-supplied game data and
controller packets for the original and the rebuilt loader.
"""
import argparse
import json
import re
import shlex
import subprocess
import time
from pathlib import Path

from device_controller import sequence, sequence_many
import os
from test_optional_input_device import (ROOT, DATA, STAGES, ctrl, rows,
    idle, wait_idle, verify_sfo, save_snapshot, restore_snapshot, TEMP_RE, crashed)

STAGES = {**STAGES, "release": ("release_stage", "REDG00001")}


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("mode", choices=STAGES)
    p.add_argument("--label", default="interactive")
    p.add_argument("--wait", type=int, default=240)
    p.add_argument("--max-run", type=int, default=600)
    p.add_argument("--keypad", action="store_true")
    p.add_argument("--autotap", type=Path)
    p.add_argument("--startlevel", nargs="+")
    p.add_argument("--save-from", type=Path)
    p.add_argument("--mission", nargs=2,type=int)
    args = p.parse_args()
    stage, title = STAGES[args.mode]
    if args.mode=="ours" and os.environ.get("RDG_STORY_TEST_STAGE")=="1":
        stage="story_stage"
    eboot = ROOT / "build" / stage / "eboot.bin"
    verify_sfo(eboot.parent / "sce_sys/param.sfo", title)
    path = "host0:" + eboot.as_posix()
    out = ROOT / "build" / "parity-device" / (
        time.strftime("%Y%m%d-%H%M%S") + "-" + args.mode + "-" + args.label)
    out.mkdir(parents=True, exist_ok=False)
    wait_idle(args.wait)
    listing = ctrl("ls", DATA)
    for name in ("autotap.txt", "keypad", "startlevel.txt", "parity_lua.txt", "parity_mission.txt"):
        if re.search(r"\b" + re.escape(name) + r"\s*$", listing, re.I | re.M):
            raise RuntimeError("Existing marker: " + name)
    old_temps = set(TEMP_RE.findall(listing))
    backup = out / "save-before"
    before = save_snapshot(backup)
    print("SAVE_BACKUP", before, flush=True)
    created = []
    proc = None
    own_pid = None
    started = time.monotonic()
    results = []

    def require_own():
        nonlocal own_pid
        if crashed(out / "device.log"):
            raise RuntimeError("Device coredump recorded")
        rr = rows()
        own = [r for r in rr if r[1] == title and r[2].casefold() == path.casefold()]
        if len(rr) != 2 or len(own) != 1 or (own_pid is not None and own[0][0] != own_pid):
            raise RuntimeError("Exclusive title not running: " + repr(rr))
        own_pid = own[0][0]

    def marker(name, data):
        f = out / name
        f.write_bytes(data)
        ctrl("cp", f, DATA + "/" + name)
        created.append(name)

    try:
        if not idle():
            raise RuntimeError("Devkit claimed before setup")
        if args.save_from:
            restore_snapshot(args.save_from)
        if args.keypad:
            marker("keypad", b"")
        if args.autotap:
            marker("autotap.txt", args.autotap.read_bytes())
        if args.startlevel:
            marker("startlevel.txt", (" ".join(args.startlevel) + "\n").encode("ascii"))
        if args.mission:
            if stage!="story_stage":
                raise ValueError("Mission fixture requires isolated story_stage")
            marker("parity_mission.txt",("%d %d\n"%tuple(args.mission)).encode("ascii"))
        if not idle():
            raise RuntimeError("Devkit claimed before launch")
        with (out / "device.log").open("wb") as log:
            proc = subprocess.Popen(["psp2run", "/console:all",
                f"/timeout:{args.max_run}", "/elf", str(eboot)],
                stdout=log, stderr=subprocess.STDOUT)
            started = time.monotonic()
            print("RUN", out.as_posix(), flush=True)
            time.sleep(2)
            for line in __import__("sys").stdin:
                cmd = shlex.split(line)
                if not cmd:
                    continue
                op = cmd[0]
                if op == "close":
                    break
                require_own()
                if op == "pad":
                    btn = int(cmd[1], 0)
                    secs = float(cmd[2]) if len(cmd) >= 3 else .15
                    axes = list(map(int, cmd[3:])) or [128] * 4
                    if len(axes) != 4 or any(not 0 <= v <= 255 for v in axes):
                        raise ValueError("Invalid axes")
                    sequence(title, btn, secs, *axes)
                elif op == "combo":
                    segments=[]
                    for item in cmd[1:]:
                        fields=item.split(":")
                        btn,secs=int(fields[0],0),float(fields[1])
                        axes=list(map(int,fields[2:])) or [128]*4
                        if len(axes)!=4 or not 0<=btn<=0xffff or not .03<=secs<=30 or any(not 0<=v<=255 for v in axes):
                            raise ValueError("Invalid combo segment")
                        segments.append((btn,secs,*axes))
                    sequence_many(title,segments)
                elif op == "wait":
                    time.sleep(float(cmd[1]))
                elif op == "shot":
                    if not re.fullmatch(r"[a-zA-Z0-9_-]+", cmd[1]):
                        raise ValueError("Invalid screenshot label")
                    if len(cmd) >= 3:
                        time.sleep(float(cmd[2]))
                    require_own()
                    try:
                        ctrl("screenshot", "app", out / (cmd[1] + ".png"))
                        print("SHOT", cmd[1], flush=True)
                    except RuntimeError as err:
                        print("SHOT_FAILED", str(err), flush=True)
                elif op == "mapcheck":
                    import cv2
                    import numpy as np
                    if not re.fullmatch(r"[a-zA-Z0-9_-]+", cmd[1]):
                        raise ValueError("Invalid map screenshot label")
                    template=cv2.imread(str(Path(cmd[2])))
                    if template is None or template.shape[:2]!=(544,960):
                        raise ValueError("Expected a confirmed English 960x544 map reference")
                    # The header, floor strip and footer are independent of
                    # room geometry and zoom level. Some small rooms have no
                    # zoom-out button, so the right-hand controls are NOT a
                    # reliable discriminator.
                    def map_error(im):
                        a=im.astype(np.int16);b=template.astype(np.int16)
                        return (np.abs(a[0:40,400:560]-b[0:40,400:560]).mean(),
                                np.abs(a[45:60,330:850]-b[45:60,330:850]).mean(),
                                np.abs(a[485:544,0:75]-b[485:544,0:75]).mean())
                    dest=out/(cmd[1]+".png")
                    for attempt in range(7):
                        require_own()
                        if attempt:
                            sequence(title,0x2000,.15)
                            time.sleep(1.0)
                            require_own()
                            sequence(title,8,.15)
                            time.sleep(.6)
                        candidate=out/(cmd[1]+f"-attempt{attempt}.png")
                        try:
                            ctrl("screenshot","app",candidate)
                        except RuntimeError as err:
                            print("MAP_CAPTURE_FAILED",str(err),flush=True)
                            continue
                        im=cv2.imread(str(candidate))
                        if im is None or im.shape!=template.shape:
                            continue
                        error=map_error(im)
                        print("MAP_CHECK",attempt,error,flush=True)
                        if all(v<2.0 for v in error):
                            dest.write_bytes(candidate.read_bytes())
                            print("MAP_CONFIRMED",cmd[1],flush=True)
                            break
                    else:
                        raise RuntimeError("Map screen not confirmed; inspect captures")
                elif op == "shakecheck":
                    import cv2
                    if not re.fullmatch(r"[a-zA-Z0-9_-]+",cmd[1]):
                        raise ValueError("Invalid QTE label")
                    crop=lambda im:im[330:417,855:943]
                    templates=[crop(cv2.imread(str(Path(f)),cv2.IMREAD_GRAYSCALE))
                               for f in cmd[2:4]]
                    gameplay=crop(cv2.imread(str(Path(cmd[4])),cv2.IMREAD_GRAYSCALE))
                    def corr(a,b):
                        return float(cv2.matchTemplate(a,b,cv2.TM_CCOEFF_NORMED)[0,0])
                    def capture(n):
                        require_own()
                        f=out/(cmd[1]+f"-{n:02d}.png")
                        ctrl("screenshot","app",f)
                        return f,crop(cv2.imread(str(f),cv2.IMREAD_GRAYSCALE))
                    seen=False
                    burst=[(0x8000,.12,128,128,128,128),(0,.12,128,128,128,128)]*5
                    # The enemy may approach at a different wall-clock rate
                    # on the two ports. Give the first prompt its own recovery
                    # window rather than timing out immediately after input.
                    deadline=time.monotonic()+30
                    n=0
                    while time.monotonic()<deadline:
                        f,im=capture(n);n+=1
                        q=max(corr(im,t) for t in templates)
                        g=corr(im,gameplay)
                        print("QTE_CHECK",n,q,g,flush=True)
                        if q>.78:
                            if not seen:
                                (out/(cmd[1]+"-prompt.png")).write_bytes(f.read_bytes())
                                deadline=time.monotonic()+8
                            seen=True
                            sequence_many(title,burst)
                        elif seen and g>.78:
                            (out/(cmd[1]+"-recovered.png")).write_bytes(f.read_bytes())
                            print("QTE_RECOVERED",cmd[1],flush=True)
                            break
                        else:
                            time.sleep(.2)
                    else:
                        raise RuntimeError("QTE recovery not confirmed")
                elif op == "save":
                    if not re.fullmatch(r"[a-zA-Z0-9_-]+", cmd[1]):
                        raise ValueError("Invalid save label")
                    print("SAVE", cmd[1], save_snapshot(out / cmd[1]), flush=True)
                else:
                    raise ValueError("Unknown command " + op)
                results.append({"command": line.strip(), "seconds": time.monotonic() - started})
                (out / "trace.json").write_text(json.dumps(results, indent=2))
                print("READY", flush=True)
    finally:
        try:
            if proc is not None:
                for pid, name, actual in rows():
                    if name == title and actual.casefold() == path.casefold() and (own_pid is None or pid == own_pid):
                        ctrl("pkill", pid)
                try:
                    proc.wait(timeout=10)
                except subprocess.TimeoutExpired:
                    proc.terminate()
                    proc.wait(timeout=10)
            print("SAVE_AFTER", save_snapshot(out / "save-after"), flush=True)
        finally:
            for name in created:
                ctrl("rm", DATA + "/" + name)
            for name in set(TEMP_RE.findall(ctrl("ls", DATA))) - old_temps:
                ctrl("rm", DATA + "/" + name)
            restore_snapshot(backup)
            after = save_snapshot(out / "save-restored")
            if after != before:
                raise RuntimeError("Save restore mismatch")
            print("RESTORED", after, flush=True)


if __name__ == "__main__":
    main()
