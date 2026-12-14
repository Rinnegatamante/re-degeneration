"""Relink the application's saved object files with replaceable libraries."""
import argparse
import hashlib
import json
import subprocess
from pathlib import Path
from sdk import softfp_sdk


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--kit", type=Path, default=Path(__file__).resolve().parents[1])
    p.add_argument("--output", type=Path, required=True)
    p.add_argument("--allow-modified", action="store_true",
                   help="Permit libraries with modified contents for relinking")
    args = p.parse_args()
    root = args.kit.resolve()
    manifest = json.loads((root / "link-manifest.json").read_text())
    sdk, gcc = softfp_sdk()
    def sha(path):
        return hashlib.sha256(path.read_bytes()).hexdigest()
    objs = []
    for row in manifest["objects"]:
        f = root / row["file"]
        if sha(f) != row["sha256"]:
            raise RuntimeError("Object mismatch: " + str(f))
        objs.append(str(f))
    libs = []
    for row in manifest["libraries"]:
        name = row["name"]
        f = root / "libraries" / name
        supplied = f.is_file()
        if not supplied:
            resolved = subprocess.check_output(
                [str(gcc), "-print-file-name=" + name], text=True).strip()
            f = Path(resolved)
        if not f.is_file():
            raise FileNotFoundError(name)
        if not args.allow_modified and sha(f) != row["sha256"]:
            raise RuntimeError("Library mismatch: " + name)
        # Preserve the SDK linker's original -l search semantics. A local
        # archive explicitly supplied by the user overrides that library.
        libs.append(str(f.resolve()) if supplied else "-l" + name[3:-2])
    out = args.output.resolve()
    out.mkdir(parents=True, exist_ok=True)
    elf = out / "loader_probe.elf"
    velf = out / "loader_probe.velf"
    eboot = out / "eboot.bin"
    subprocess.run([str(gcc), "-mfloat-abi=softfp", "-Wl,-q,--gc-sections",
                    *objs, "-Wl,--start-group", *libs, "-Wl,--end-group",
                    "-o", str(elf)], check=True)
    subprocess.run([str(sdk / "bin/vita-elf-create.exe"), str(elf), str(velf)], check=True)
    subprocess.run([str(sdk / "bin/vita-make-fself.exe"), str(velf), str(eboot)], check=True)
    digest = sha(eboot)
    print("Relinked eboot SHA-256:", digest)
    if not args.allow_modified and digest != manifest["eboot_sha256"]:
        raise RuntimeError("Relinked executable differs from the tested baseline")


if __name__ == "__main__":
    main()
