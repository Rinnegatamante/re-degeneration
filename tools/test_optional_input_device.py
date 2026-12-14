"""Replay the same marker scripts on both eboots, preserving the user's save.

Run on the shared devkit only. A timeout is a blocked test, not a pass.
Screenshots and console logs stay under the ignored build directory.
"""
import argparse
import hashlib
import json
import re
import struct
import subprocess
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DATA = "ux0:data/redegeneration"
SAVE = DATA + "/data/files/savedata2.i3d"
FILES = DATA + "/data/files"
SAVE_RE = re.compile(r"\b(savedata\d+\.i3d)\s*$", re.I | re.M)
TEMP_RE = re.compile(r"\b(intro-rdg-[a-f0-9]{8}-\d+\.mp4)\s*$", re.I | re.M)
STAGES = {"original": ("reference_stage", "REDG00001"),
          "ours": ("loader_probe", "RDGPRB001")}


def ctrl(*args):
    p = subprocess.run(["psp2ctrl", *map(str, args)], capture_output=True,
                       text=True, errors="replace", timeout=30)
    if p.returncode:
        raise RuntimeError(f"psp2ctrl {args}: {p.stdout} {p.stderr}")
    return p.stdout


def rows():
    return re.findall(r"^\s*(0x[0-9a-f]+)\s+0x[0-9a-f]+\s+(\S+)\s+(.+?)\s*$",
                      ctrl("plist"), re.I | re.M)


def idle():
    p = rows()
    return len(p) == 1 and p[0][1:] == ("SceShell", "vs0:vsh/shell/shell.self")


def wait_idle(seconds):
    deadline = time.monotonic() + seconds
    stable = None
    while True:
        if idle():
            if stable is None:
                stable = time.monotonic()
            elif time.monotonic() - stable >= 5:
                return
        else:
            stable = None
        if time.monotonic() >= deadline:
            raise RuntimeError("DEVKIT_BUSY: " + repr(rows()))
        time.sleep(1)


def verify_sfo(path, title):
    b = path.read_bytes()
    magic, _, k, d, n = struct.unpack_from("<5I", b)
    assert magic == 0x46535000
    attrs = {}
    for i in range(n):
        ko, fmt, size, _, offset = struct.unpack_from("<HHIII", b, 20 + i*16)
        name = b[k+ko:b.index(0, k+ko)].decode("ascii")
        attrs[name] = b[d+offset:d+offset+size]
    assert struct.unpack("<I", attrs["ATTRIBUTE2"])[0] == 12
    assert attrs["TITLE_ID"].rstrip(b"\0").decode() == title


def hashes(directory):
    return {f.name: hashlib.sha256(f.read_bytes()).hexdigest()
            for f in directory.glob("savedata*.i3d")}


def save_snapshot(directory):
    directory.mkdir(parents=True, exist_ok=True)
    for name in SAVE_RE.findall(ctrl("ls", FILES)):
        ctrl("cp", FILES + "/" + name, directory / name)
    return hashes(directory)


def restore_snapshot(directory):
    expected = hashes(directory)
    for name in SAVE_RE.findall(ctrl("ls", FILES)):
        if name not in expected:
            ctrl("rm", FILES + "/" + name)
    for name in expected:
        ctrl("cp", directory / name, FILES + "/" + name)
    return expected


def crashed(log):
    if not log.is_file():
        return False
    with log.open("rb") as f:
        # All coredumps include this marker even if the app remains in plist.
        return b"[coredump] start" in f.read().lower()


def test(mode, keypad, out, wait):
    stage, title = STAGES[mode]
    eboot = ROOT / "build" / stage / "eboot.bin"
    verify_sfo(eboot.parent / "sce_sys/param.sfo", title)
    expected = "host0:" + eboot.as_posix()
    out.mkdir(parents=True, exist_ok=False)
    wait_idle(wait)
    listing = ctrl("ls", DATA)
    if re.search(r"\b(?:autotap\.txt|keypad)\s*$", listing, re.M | re.I):
        raise RuntimeError("Existing optional input marker; refusing to overwrite")
    backup = out / "save-before"
    before = save_snapshot(backup)
    old_temps = set(TEMP_RE.findall(listing))
    print(mode, "keypad" if keypad else "normal",
          "backup", before, flush=True)
    script = out / "autotap.txt"
    if keypad:
        # All five guest key mappings, stick threshold crossings, and a
        # simultaneous scripted touchscreen contact.
        script.write_text(
            "15000 tap 480 270 120\n17000 btn 0x10 180\n"
            "18000 btn 0x40 180\n19000 stick 0 128 500\n"
            "20000 stick 255 128 500\n21000 btn 0x4000 180\n"
            "23000 key 23 120\n", encoding="ascii")
        captures = [12, 16, 22, 27, 32]
    else:
        # Title -> New Game -> first difficulty -> movie skip -> movement.
        # The screenshots determine whether each requested transition occurred.
        script.write_text(
            "16000 btn 0x8 180\n20000 tap 480 258 120\n"
            "24000 tap 480 278 120\n28000 key 23 120\n"
            "32000 tap 480 270 120\n37000 btn 0x2000 180\n"
            "40000 stick 128 0 1200\n44000 btn 0x2000 180\n",
            encoding="ascii")
        captures = [12, 19, 23, 27, 31, 35, 39, 43, 48]
    written = []
    proc = None
    try:
        if not idle():
            raise RuntimeError("Devkit claimed before test")
        ctrl("cp", script, DATA + "/autotap.txt")
        written.append(DATA + "/autotap.txt")
        if keypad:
            marker = out / "keypad"
            marker.write_bytes(b"")
            ctrl("cp", marker, DATA + "/keypad")
            written.append(DATA + "/keypad")
        if not idle():
            raise RuntimeError("Devkit claimed before launch")
        with (out / "device.log").open("wb") as log:
            proc = subprocess.Popen(["psp2run", "/console:all",
                                     f"/timeout:{captures[-1]+12}",
                                     "/elf", str(eboot)],
                                    stdout=log, stderr=subprocess.STDOUT)
            started = time.monotonic()
            shots = []
            pid = None
            for t in captures:
                time.sleep(max(0, started+t-time.monotonic()))
                if crashed(out / "device.log"):
                    raise RuntimeError("Device coredump recorded")
                p = rows()
                own = [r for r in p if r[1] == title and r[2].casefold() == expected.casefold()]
                if len(p) != 2 or len(own) != 1 or (pid is not None and own[0][0] != pid):
                    raise RuntimeError("Expected exclusive title not running: " + repr(p))
                pid = own[0][0]
                name = f"t{t:03d}.png"
                try:
                    ctrl("screenshot", "app", out / name)
                except RuntimeError as error:
                    print("Capture unavailable:", error, flush=True)
                    shots.append({"file": None, "seconds": time.monotonic()-started,
                                  "error": str(error)})
                    (out / "captures.json").write_text(json.dumps(shots, indent=2))
                    continue
                shots.append({"file": name, "seconds": time.monotonic()-started})
                (out / "captures.json").write_text(json.dumps(shots, indent=2))
                print(mode, "keypad" if keypad else "normal", name, flush=True)
    finally:
        # Kill only the exact host0 eboot started by this test, never a
        # different title or a process from another project.
        errors = []
        try:
            if proc is not None:
                for pid, name, path in rows():
                    if name == title and path.casefold() == expected.casefold():
                        ctrl("pkill", pid)
                try:
                    proc.wait(timeout=10)
                except subprocess.TimeoutExpired:
                    proc.terminate()
                    proc.wait(timeout=10)
        except Exception as error:
            errors.append(str(error))
        finally:
            for path in written:
                try:
                    ctrl("rm", path)
                except Exception as error:
                    errors.append(str(error))
            for name in set(TEMP_RE.findall(ctrl("ls", DATA))) - old_temps:
                ctrl("rm", DATA + "/" + name)
            restore_snapshot(backup)
            if save_snapshot(out / "save-restored") != before:
                raise RuntimeError("Save restore verification failed")
            print(mode, "save restored byte-for-byte", flush=True)
        if errors:
            raise RuntimeError("Device cleanup errors: " + "; ".join(errors))


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--wait", type=int, default=120)
    p.add_argument("--mode", choices=["original", "ours", "both"], default="both")
    p.add_argument("--test", choices=["normal", "keypad", "both"], default="both")
    a = p.parse_args()
    out = ROOT / "build" / ("optional-device-" + time.strftime("%Y%m%d-%H%M%S"))
    modes = STAGES if a.mode == "both" else (a.mode,)
    tests = (False, True) if a.test == "both" else (a.test == "keypad",)
    for keypad in tests:
        for mode in modes:
            test(mode, keypad, out / (mode + ("-keypad" if keypad else "-normal")), a.wait)


if __name__ == "__main__":
    main()
