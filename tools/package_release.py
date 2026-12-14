"""Package the already-tested ordinary eboot with user-supplied LiveArea files.

Only the explicit metadata/artwork allowlist is imported from the reference.
No game data or reference executable enters the VPK.
"""
import argparse
import hashlib
import json
import struct
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCE_FILES = (
    "sce_sys/param.sfo",
    "sce_sys/icon0.png",
    "sce_sys/pic0.png",
    "sce_sys/livearea/contents/bg0.png",
    "sce_sys/livearea/contents/startup.png",
    "sce_sys/livearea/contents/frame3.png",
    "sce_sys/livearea/contents/template.xml",
)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def sfo_fields(data):
    magic, version, keys, values, count = struct.unpack_from("<5I", data)
    if magic != 0x46535000 or version != 0x101:
        raise ValueError("Invalid SFO")
    fields = {}
    for i in range(count):
        key, fmt, size, capacity, offset = struct.unpack_from(
            "<HHIII", data, 20 + i * 16)
        name = data[keys + key:data.index(0, keys + key)].decode("ascii")
        val = data[values + offset:values + offset + size]
        if size > capacity or len(val) != size:
            raise ValueError("Invalid SFO field: " + name)
        fields[name] = (struct.unpack("<I", val)[0] if fmt == 0x404
                        else val.rstrip(b"\0").decode("utf-8"))
    return fields


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--reference", type=Path, default=ROOT / "reference/redegeneration.vpk")
    p.add_argument("--eboot", type=Path, default=ROOT / "build/loader_probe/eboot.bin")
    p.add_argument("--expect-eboot-sha256", required=True)
    p.add_argument("--output", type=Path, default=ROOT / "build/release/RE-Degeneration.vpk")
    args = p.parse_args()
    eboot = args.eboot.read_bytes()
    if sha(eboot) != args.expect_eboot_sha256.lower():
        raise ValueError("Input eboot does not match the explicitly approved tested build")
    if eboot[:4] != b"SCE\0":
        raise ValueError("Input eboot is not a SELF")
    with zipfile.ZipFile(args.reference) as ref:
        files = {name: ref.read(name) for name in SCE_FILES}
        if sha(ref.read("eboot.bin")) == sha(eboot):
            raise ValueError("Refusing to package the original reference eboot")
    metadata = sfo_fields(files["sce_sys/param.sfo"])
    expected = {"TITLE_ID": "REDG00001", "TITLE": "RE Degeneration",
                "STITLE": "RE Degeneration", "ATTRIBUTE2": 12}
    for name, value in expected.items():
        if metadata.get(name) != value:
            raise ValueError(f"Unexpected reference {name}: {metadata.get(name)!r}")
    files["eboot.bin"] = eboot
    files["LICENSE"] = (ROOT / "LICENSE").read_bytes()
    files["THIRD_PARTY_NOTICES.md"] = (ROOT / "THIRD_PARTY_NOTICES.md").read_bytes()
    files["licenses/so_util-MIT.txt"] = (ROOT / "third_party/so_util/LICENSE").read_bytes()
    for name in ("COPYING.LGPLv2.1", "COPYING.LGPLv3", "COPYING.GPLv3", "LICENSE.md"):
        files["licenses/FFmpeg-" + name] = (
            ROOT / "build/ffmpeg-softfp/ffmpeg-6.1.3" / name).read_bytes()
    for lib in ("dr_mp3", "dr_wav"):
        data = (ROOT / "third_party/dr_libs" / (lib + ".h")).read_bytes()
        start = data.rindex(b"This software is available as a choice")
        files["licenses/" + lib + ".txt"] = data[start:]
    args.output.parent.mkdir(parents=True, exist_ok=True)
    if args.output.resolve() == args.reference.resolve():
        raise ValueError("Output must not overwrite the reference VPK")
    temp = args.output.with_suffix(".tmp")
    with zipfile.ZipFile(temp, "w", compression=zipfile.ZIP_DEFLATED,
                         compresslevel=9) as vpk:
        for name, data in files.items():
            info = zipfile.ZipInfo(name, date_time=(2026, 12, 14, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = 0o100644 << 16
            vpk.writestr(info, data, compress_type=zipfile.ZIP_DEFLATED,
                         compresslevel=9)
    with zipfile.ZipFile(temp) as vpk:
        if vpk.testzip() is not None or len(vpk.namelist()) != len(files):
            raise RuntimeError("VPK archive validation failed")
        for name, data in files.items():
            if vpk.read(name) != data:
                raise RuntimeError("VPK member mismatch: " + name)
    temp.replace(args.output)
    # Test the exact packaged bytes, with original title ID and ATTRIBUTE2=12.
    stage = ROOT / "build/release_stage"
    with zipfile.ZipFile(args.output) as vpk:
        for name in ("eboot.bin", *SCE_FILES):
            dst = stage / name
            dst.parent.mkdir(parents=True, exist_ok=True)
            dst.write_bytes(vpk.read(name))
    report = {
        "metadata": metadata,
        "eboot_sha256": sha(eboot),
        "vpk_sha256": sha(args.output.read_bytes()),
        "vpk_bytes": args.output.stat().st_size,
        "reference_vpk_sha256": sha(args.reference.read_bytes()),
        "reference_sce_sys_identical": True,
        "entries": {name: {"sha256": sha(data), "bytes": len(data)}
                    for name, data in files.items()},
    }
    args.output.with_suffix(".manifest.json").write_text(
        json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(args.output)
    print(json.dumps({k: report[k] for k in ("metadata", "eboot_sha256",
                                              "vpk_sha256", "vpk_bytes")}, indent=2))


if __name__ == "__main__":
    main()
