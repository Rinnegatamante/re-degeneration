"""Extract and fingerprint an unencrypted Vita FSELF without executing it."""
import argparse
import hashlib
import json
import re
import struct
import zipfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PIN = "a8d20b47b482ddb4b55eaed3c327daE57379c6a84a88e866932b397e3e331598".lower()

def sha(data):
    return hashlib.sha256(data).hexdigest()

def extract(vpk, out):
    blob = vpk.read_bytes()
    if sha(blob) != PIN:
        raise ValueError("Unexpected VPK SHA-256; do not silently change the target")
    with zipfile.ZipFile(vpk) as archive:
        members = [{"name": i.filename, "size": i.file_size} for i in archive.infolist()]
        b = archive.read("eboot.bin")
    out.mkdir(parents=True, exist_ok=True)
    (out / "eboot.bin").write_bytes(b)
    if b[:4] != b"SCE\0":
        raise ValueError("Not a SELF")
    elf_size = struct.unpack_from("<Q", b, 0x18)[0]
    elf_off, ph_off, _, info_off = struct.unpack_from("<4Q", b, 0x40)
    eh = struct.unpack_from("<16sHHIIIIIHHHHHH", b, elf_off)
    if eh[0][:6] != b"\x7fELF\x01\x01" or eh[2] != 40 or eh[9] != 32:
        raise ValueError("Expected little-endian ELF32 ARM")
    elf = bytearray(elf_size)
    elf[:eh[8]] = b[elf_off:elf_off + eh[8]]
    elf[eh[5]:eh[5] + eh[9] * eh[10]] = b[ph_off:ph_off + eh[9] * eh[10]]
    segments = []
    strings = []
    for i in range(eh[10]):
        typ, off, va, pa, filesz, memsz, flags, align = struct.unpack_from("<8I", b, ph_off + i * 32)
        src, size, compression, encryption = struct.unpack_from("<4Q", b, info_off + i * 32)
        if encryption != 2 or src + size > len(b) or off + filesz > len(elf):
            raise ValueError(f"Unsupported or invalid segment {i}")
        packed = b[src:src + size]
        if compression == 2:
            raw = zlib.decompress(packed)
        elif compression == 1:
            raw = packed
        else:
            raise ValueError(f"Unknown compression {compression}")
        if len(raw) != filesz:
            raise ValueError(f"Incorrect decompressed length for segment {i}")
        elf[off:off + filesz] = raw
        (out / f"segment{i}.bin").write_bytes(raw)
        levels = [level for level in range(10) if compression == 2 and zlib.compress(raw, level) == packed]
        segments.append(dict(index=i, type=hex(typ), offset=hex(off), va=hex(va),
            filesz=filesz, memsz=memsz, flags=flags, alignment=align,
            packed_offset=hex(src), packed_size=size, sha256=sha(raw), exact_zlib_levels=levels))
        if typ == 1:
            strings.extend(f"{va + m.start():08x} {m.group().decode('ascii')}" for m in re.finditer(rb"[ -~]{6,}", raw))
    (out / "reference.elf").write_bytes(elf)
    (out / "strings.txt").write_text("\n".join(strings) + "\n", encoding="utf-8")
    report = dict(vpk_sha256=sha(blob), eboot_sha256=sha(b), eboot_size=len(b),
        reconstructed_elf_sha256=sha(elf), elf_size=len(elf),
        entry=hex(eh[4]), section_count=eh[12], zlib_version=zlib.ZLIB_RUNTIME_VERSION,
        members=members, segments=segments)
    (out / "inventory.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report, indent=2))

if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--vpk", type=Path, default=ROOT / "reference" / "redegeneration.vpk")
    p.add_argument("--out", type=Path, default=ROOT / "analysis")
    args = p.parse_args()
    extract(args.vpk, args.out)
