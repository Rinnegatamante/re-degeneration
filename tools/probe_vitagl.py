"""Compile public vitaGL translation units from a local checkout, read-only."""
import argparse
import hashlib
import io
import json
import subprocess
from pathlib import Path
from elftools.elf.elffile import ELFFile
from elftools.elf.sections import SymbolTableSection
from match_archives import ROOT, signatures, find
from sdk import softfp_sdk

def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, default=Path("F:/Ubuntu/vitaGL"))
    parser.add_argument("--unit", default="texture_callbacks")
    args = parser.parse_args()
    sdk, gcc = softfp_sdk()
    source = args.source.resolve()
    unit = source / "source" / (args.unit + ".c")
    if not unit.is_file():
        raise FileNotFoundError(unit)
    revision = subprocess.check_output(["git", "-C", str(source), "rev-parse", "HEAD"], text=True).strip()
    rx = (ROOT / "analysis/segment0.bin").read_bytes()
    baseline = json.loads((ROOT / "analysis/archive_matches_softfp.json").read_text())
    known = {}
    for m in baseline["matches"]:
        if m["archive"] == "libvitaGL.a" and m["member"] == args.unit + ".o" and len(m["offsets"]) == 1:
            known[m["name"]] = int(m["offsets"][0], 16)
    out = ROOT / "build" / "probe_vitagl" / args.unit
    out.mkdir(parents=True, exist_ok=True)
    results = []
    for opt in ("-O2", "-O3", "-Os"):
        obj = out / (opt[1:] + ".o")
        flags = [opt, "-ffast-math", "-mtune=cortex-a9", "-mfpu=neon",
                 "-mfloat-abi=softfp", "-mthumb", "-mfp16-format=ieee",
                 "-DHAVE_SOFTFP_ABI", "-I" + str(source / "source")]
        subprocess.run([str(gcc), *flags, "-c", str(unit), "-o", str(obj)], check=True)
        matches = []
        for name,size,thumb,spans,anchor,known_bytes in signatures(obj.read_bytes()):
            hits = find(rx, size, thumb, spans, anchor)
            if name in known:
                hits = [h for h in hits if h == known[name]]
            if len(hits) == 1:
                matches.append(dict(name=name, size=size, address=hex(0x81000000+hits[0]),
                    exact=known_bytes==size, known_archive_address=name in known))
        row = dict(flags=flags, object_sha256=sha(obj), matches=matches,
                   exact=sum(m["exact"] for m in matches))
        results.append(row)
        print(opt, "unique", len(matches), "exact", row["exact"], flush=True)
    report = dict(sdk=str(sdk), source=str(unit), revision=revision,
                  source_sha256=sha(unit), results=results)
    (out / "report.json").write_text(json.dumps(report, indent=2)+"\n")

if __name__ == "__main__":
    main()
