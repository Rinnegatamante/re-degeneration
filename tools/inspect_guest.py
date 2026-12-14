"""Inventory the user's locally supplied Android build without copying it out."""
import argparse
import collections
import hashlib
import io
import json
import zipfile
from pathlib import Path

from elftools.elf.elffile import ELFFile
from elftools.elf.relocation import RelocationSection

ROOT = Path(__file__).resolve().parents[1]
APK_SHA = "6654b4af083a899b5c75de92a66b485435b3ce6ac65afbe96082d5ede4eb23d2"
SO_SHA = "ce6c9f6f7339f226c1f060744ddb89d7b187d01a8b20571cd417896bf4c4fcf0"
S3E_SHA = "3b673d9e88071ad6a83ff892eef394447cf4cb81e540a11ae31f9265a181c271"

def sha(b):
    return hashlib.sha256(b).hexdigest()

def get_apk(path):
    if path.suffix.lower() == ".apk":
        return path.read_bytes()
    with zipfile.ZipFile(path) as archive:
        names = [name for name in archive.namelist() if name.lower().endswith(".apk")]
        if len(names) != 1:
            raise ValueError("Supply exactly one local APK")
        return archive.read(names[0])

def inspect(apk):
    with zipfile.ZipFile(io.BytesIO(apk)) as archive:
        so = archive.read("lib/armeabi/libjirobiodg.so")
        s3e = archive.read("assets/biohazard.s3e")
        if sha(so) != SO_SHA or sha(s3e) != S3E_SHA:
            raise ValueError("Unsupported internal Android build")
        members = [{"name": i.filename, "size": i.file_size,
                    "compression": i.compress_type, "crc32": f"{i.CRC:08x}"}
                   for i in archive.infolist() if i.filename.startswith(("assets/", "lib/"))]
    elf = ELFFile(io.BytesIO(so))
    if elf.elfclass != 32 or not elf.little_endian or elf["e_machine"] != "EM_ARM":
        raise ValueError("Unexpected guest architecture")
    dynsym = elf.get_section_by_name(".dynsym")
    undefined = {s.name: dict(type=s["st_info"]["type"], bind=s["st_info"]["bind"])
                 for s in dynsym.iter_symbols() if s.name and s["st_shndx"] == "SHN_UNDEF"}
    relocations = collections.Counter()
    required = collections.defaultdict(list)
    segments = [dict(type=p["p_type"], vaddr=hex(p["p_vaddr"]), filesz=p["p_filesz"],
                     memsz=p["p_memsz"], flags=p["p_flags"]) for p in elf.iter_segments()]
    for section in elf.iter_sections():
        if not isinstance(section, RelocationSection):
            continue
        for r in section.iter_relocations():
            typ = r["r_info_type"]
            relocations[str(typ)] += 1
            sym = dynsym.get_symbol(r["r_info_sym"])
            if sym.name and sym["st_shndx"] == "SHN_UNDEF":
                required[sym.name].append(dict(type=typ, offset=hex(r["r_offset"])))
    exports = {s.name: dict(value=hex(s["st_value"]), size=s["st_size"])
               for s in dynsym.iter_symbols() if s.name and s["st_shndx"] != "SHN_UNDEF"
               and s.name.startswith("JNI_")}
    dependencies = [tag.needed for tag in elf.get_section_by_name(".dynamic").iter_tags()
                    if tag.entry.d_tag == "DT_NEEDED"]
    return dict(apk_sha256=sha(apk), reference_apk=sha(apk)==APK_SHA,
                so_sha256=sha(so), s3e_sha256=sha(s3e), members=members,
                segments=segments, dependencies=dependencies, exports=exports,
                relocations=dict(relocations), undefined=undefined,
                required=dict(sorted(required.items())),
                unused_undefined=sorted(set(undefined)-set(required)),
                init_array=elf.get_section_by_name(".init_array") is not None)

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--apk", type=Path, default=ROOT/"Game Files for PSVA.zip")
    args = p.parse_args()
    result = inspect(get_apk(args.apk))
    output = ROOT/"analysis"/"guest_inventory.json"
    output.parent.mkdir(exist_ok=True)
    output.write_text(json.dumps(result, indent=2)+"\n", encoding="utf-8")
    print("Undefined:", len(result["undefined"]), "required by relocations:", len(result["required"]))
    print("Relocations:", sum(result["relocations"].values()), result["relocations"])
    print("JNI exports:", result["exports"])
    print("Unused undefined:", result["unused_undefined"])

if __name__ == "__main__":
    main()
