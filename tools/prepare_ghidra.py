"""Prepare conservative symbol seeds from local archive matching."""
import csv
import json
from collections import defaultdict
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
analysis = ROOT / "analysis"
data = json.loads((analysis / "archive_matches_softfp.json").read_text())
groups = defaultdict(list)
for m in data["matches"]:
    if len(m["addresses"]) == 1:
        groups[m["addresses"][0]].append(m)
with (analysis / "ghidra_seeds_softfp.tsv").open("w", newline="", encoding="utf-8") as f:
    writer = csv.writer(f, delimiter="\t", lineterminator="\n")
    for addr, matches in sorted(groups.items(), key=lambda x:int(x[0],16)):
        if len({m["thumb"] for m in matches}) != 1:
            continue
        # Prefer exact and longer signatures; do not treat alias choice as proven.
        m = max(matches, key=lambda x: (x["exact"], x["known_bytes"], x["size"], x["name"]))
        writer.writerow([addr, "1" if m["thumb"] else "0",
                         m["size"], m["name"], m["archive"],
                         "exact" if m["exact"] else "relocation-masked"])
print("Prepared", len(groups), "distinct candidate addresses")
