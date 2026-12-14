"""Conservative function signatures for local ELF archives, not decompilation.

Ignore four bytes around each relocation; the remaining bytes must agree.
Do not count aliases or overlapping intervals twice. Ambiguous hits are retained
in the report but excluded from coverage.
"""
import argparse
import hashlib
import io
import json
import subprocess
from collections import Counter
from pathlib import Path
from elftools.elf.elffile import ELFFile
from elftools.elf.relocation import RelocationSection
from elftools.elf.sections import SymbolTableSection
from sdk import softfp_sdk

ROOT = Path(__file__).resolve().parents[1]
DEFAULT = ["vitaGL", "c", "m", "gcc", "z", "minizip", "png", "jpeg",
           "zip", "mathneon", "vitashark", "vita2d", "pthread", "dl",
           "kubridge_stub", "stdc++", "supc++"]

def members(path):
    data = path.read_bytes()
    if data[:8] != b"!<arch>\n":
        raise ValueError(f"Not a regular ar archive: {path}")
    pos, names = 8, b""
    while pos < len(data):
        h = data[pos:pos+60]
        if len(h) != 60 or h[58:60] != b"`\n":
            raise ValueError(f"Bad member at {pos}")
        size = int(h[48:58].strip())
        body = data[pos+60:pos+60+size]
        name = h[:16].decode("ascii").strip()
        pos += 60 + size + size % 2
        if name == "//":
            names = body
            continue
        if name in ("/", "/SYM64/"):
            continue
        if name.startswith("/") and name[1:].isdigit():
            name = names[int(name[1:]):].split(b"/\n", 1)[0].decode("ascii", "replace")
        if name.startswith("#1/"):
            n = int(name[3:])
            name, body = body[:n].rstrip(b"\0").decode("ascii", "replace"), body[n:]
        if body.startswith(b"\x7fELF"):
            yield name.rstrip("/"), body

def merge(intervals):
    out = []
    for a,b in sorted(intervals):
        if out and a <= out[-1][1]:
            out[-1] = (out[-1][0], max(out[-1][1], b))
        else:
            out.append((a,b))
    return out

def signatures(blob):
    elf = ELFFile(io.BytesIO(blob))
    if elf["e_machine"] != "EM_ARM" or elf["e_type"] != "ET_REL":
        return
    sections = list(elf.iter_sections())
    relocs = {}
    for sec in sections:
        if isinstance(sec, RelocationSection):
            relocs.setdefault(sec["sh_info"], []).extend(r["r_offset"] for r in sec.iter_relocations())
    for symtab in sections:
        if not isinstance(symtab, SymbolTableSection):
            continue
        for sym in symtab.iter_symbols():
            if sym["st_info"]["type"] != "STT_FUNC":
                continue
            idx, val, size = sym["st_shndx"], sym["st_value"], sym["st_size"]
            if not isinstance(idx, int) or size < 16:
                continue
            sec = sections[idx]
            if not sec["sh_flags"] & 4:
                continue
            start = val & ~1
            raw = sec.data()[start:start+size]
            if len(raw) != size:
                continue
            masks = merge((max(0,r-start), min(size,r-start+4))
                          for r in relocs.get(idx, []) if r < start+size and r+4 > start)
            spans, cursor = [], 0
            for a,b in masks + [(size,size)]:
                if cursor < a:
                    spans.append((cursor,raw[cursor:a]))
                cursor = b
            if not spans:
                continue
            anchor = max(spans, key=lambda x:len(x[1]))
            known = sum(len(s) for _,s in spans)
            if len(anchor[1]) < 12 or known < 16 or known < size // 2:
                continue
            yield sym.name, size, bool(val&1), spans, anchor, known

def find(rx, size, thumb, spans, anchor):
    off, pattern = anchor
    hits, pos = [], 0
    while True:
        at = rx.find(pattern, pos)
        if at < 0:
            return hits
        pos = at + 1
        start = at - off
        if start < 0 or start+size > len(rx) or start % (2 if thumb else 4):
            continue
        if all(rx[start+i:start+i+len(s)] == s for i,s in spans):
            hits.append(start)
            if len(hits) >= 16:
                return hits

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--lib", nargs="+", default=DEFAULT)
    parser.add_argument("--archive", action="append", type=Path, default=[])
    parser.add_argument("--rx", type=Path, default=ROOT/"analysis"/"segment0.bin")
    parser.add_argument("--out", type=Path, default=ROOT/"analysis"/"archive_matches_softfp.json")
    args = parser.parse_args()
    sdk, gcc = softfp_sdk()
    print(f"SDK: {sdk} (softfp)", flush=True)
    rx = args.rx.read_bytes()
    archives = list(args.archive)
    for name in args.lib:
        fname = f"lib{name}.a"
        p = Path(subprocess.check_output([str(gcc), f"-print-file-name={fname}"], text=True).strip())
        if p.is_file():
            if not p.resolve().is_relative_to(sdk):
                raise ValueError(f"Archive resolved outside softfp SDK: {p}")
            archives.append(p.resolve())
    matches, counts = [], {}
    for path in dict.fromkeys(archives):
        stats = Counter()
        for member, blob in members(path):
            for name,size,thumb,spans,anchor,known in signatures(blob):
                stats["eligible"] += 1
                hits = find(rx,size,thumb,spans,anchor)
                if not hits:
                    continue
                stats["unique" if len(hits)==1 else "ambiguous"] += 1
                if len(hits)==1 and known==size:
                    stats["exact"] += 1
                matches.append(dict(archive=path.name, member=member, name=name,
                    size=size, thumb=thumb, known_bytes=known,
                    exact=known==size, offsets=[hex(x) for x in hits],
                    addresses=[hex(0x81000000+x) for x in hits]))
        counts[str(path)] = dict(sha256=hashlib.sha256(path.read_bytes()).hexdigest(), **stats)
        print(path.name, dict(stats), flush=True)
    unique = [m for m in matches if len(m["offsets"])==1]
    def coverage(items):
        return sum(b-a for a,b in merge((int(m["offsets"][0],16),int(m["offsets"][0],16)+m["size"]) for m in items))
    summary = dict(rx_size=len(rx), unique_signatures=len(unique),
        exact_signatures=sum(m["exact"] for m in unique),
        distinct_addresses=len({m["offsets"][0] for m in unique}),
        exact_distinct_addresses=len({m["offsets"][0] for m in unique if m["exact"]}),
        unique_function_ranges_bytes=coverage(unique),
        exact_function_ranges_bytes=coverage([m for m in unique if m["exact"]]))
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(dict(sdk=str(sdk), compiler=str(gcc),
        summary=summary, archives=counts, matches=matches),indent=2)+"\n")
    print(summary)

if __name__ == "__main__":
    main()
