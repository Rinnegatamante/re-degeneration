"""Fetch only the pinned public port package, never commercial game data."""
import hashlib
from pathlib import Path
from urllib.request import urlopen
from inspect_reference import PIN

ROOT = Path(__file__).resolve().parents[1]
COMMIT = "9b5a722c150d5380a1c7ba8dcec7a3c69b3cb0a7"
BASE = f"https://raw.githubusercontent.com/papilenote/vita-ports/{COMMIT}/Resident%20Evil%20Degeneration"
def main():
    out = ROOT / "reference"
    out.mkdir(exist_ok=True)
    target = out / "redegeneration.vpk"
    if target.exists():
        blob = target.read_bytes()
    else:
        with urlopen(BASE + "/redegeneration.vpk", timeout=60) as response:
            blob = response.read()
    if hashlib.sha256(blob).hexdigest() != PIN:
        raise ValueError("Reference VPK hash mismatch")
    if not target.exists():
        target.write_bytes(blob)
    print(f"Verified {target}: {PIN}")
if __name__ == "__main__":
    main()
