"""Collect local release/relink evidence, without bundling proprietary inputs.

The resulting kit is a working relink fixture, NOT a certification that
all SDK dependency source packages have been matched.
"""
import ast
import hashlib
import json
import shutil
import subprocess
import zipfile
from pathlib import Path
from sdk import softfp_sdk

ROOT = Path(__file__).resolve().parents[1]


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    sdk, gcc = softfp_sdk()
    tested = ROOT / "build/loader_probe"
    release = ROOT / "build/release"
    approved = json.loads((release / "RE-Degeneration.manifest.json").read_text())
    if sha(tested / "eboot.bin") != approved["eboot_sha256"]:
        raise RuntimeError("Tested build changed since packaging")
    kit = release / "relink-kit"
    kit.mkdir(exist_ok=True)
    def put(src, dest):
        f = kit / dest
        f.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(src, f)
        return f
    assignments = ast.parse((ROOT / "tools/build_loader_probe.py").read_text())
    lists = {n.targets[0].id: ast.literal_eval(n.value)
             for n in assignments.body if isinstance(n, ast.Assign)
             and isinstance(n.targets[0], ast.Name)
             and n.targets[0].id in ("sources", "libraries")}
    objs = []
    for src in lists["sources"] + ["src/video_software.c"]:
        name = Path(src).stem + ".o"
        rel = "objects/" + name
        f = put(tested / name, rel)
        objs.append({"file": rel, "sha256": sha(f)})
    ff = ROOT / "build/ffmpeg-softfp"
    ff_source = ff / "ffmpeg-6.1.3"
    libs = []
    for lib in ("libavformat", "libavcodec", "libswresample", "libavutil"):
        name = lib + ".a"
        f = put(ff_source / lib / name, "libraries/" + name)
        libs.append({"name": name, "sha256": sha(f), "origin": "FFmpeg 6.1.3"})
    # Keep SDK archives external. The exact original hashes are recorded;
    # users may place rebuilt/modified libraries in libraries/ instead.
    for lib in lists["libraries"]:
        name = "lib" + lib + ".a"
        f = Path(subprocess.check_output([str(gcc), "-print-file-name=" + name],
                                         text=True).strip())
        libs.append({"name": name, "sha256": sha(f), "origin": "softfp VitaSDK"})
    manifest = {"eboot_sha256": approved["eboot_sha256"], "objects": objs,
                "libraries": libs, "compiler": subprocess.check_output(
                    [str(gcc), "--version"], text=True).splitlines()[0]}
    (kit / "link-manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    put(ff / "ffmpeg-6.1.3.tar.xz", "dependency-sources/ffmpeg-6.1.3.tar.xz")
    for name in ("config.h", "config_components.h", "ffbuild/config.mak"):
        put(ff_source / name, "dependency-sources/ffmpeg-config/" + name)
    put(ff / "build.sh", "dependency-sources/ffmpeg-config/build.sh")
    # The installed vitaGL embeds this revision in its splash screen.
    # Only the revision, not the historical complete build flags, is verified.
    vg = next(row for row in libs if row["name"] == "libvitaGL.a")
    vg_archive = Path(subprocess.check_output(
        [str(gcc), "-print-file-name=libvitaGL.a"], text=True).strip())
    revision = "74c5a4a9b6f6de7d470781b42933fe735eaaeac6"
    if sha(vg_archive) != vg["sha256"] or b"#74c5a4a\0" not in vg_archive.read_bytes():
        raise RuntimeError("vitaGL revision does not match the recorded archive")
    dst = kit / "dependency-sources/vitaGL-74c5a4a.zip"
    subprocess.run(["git", "-C", str(ROOT.parent / "vitaGL"), "archive", "--format=zip",
                    "--output=" + str(dst), revision], check=True)
    # These are candidate source revisions, not verified archive matches.
    for repo, rev in (("vitaShaRK", "df24065e65098b2d1ac533760109ad4367573f28"),
                      ("SceShaccCgExt", "102192366c25fe7b8fec073d665494b6172605c3")):
        dst = kit / ("dependency-sources/" + repo + "-candidate-" + rev[:7] + ".zip")
        subprocess.run(["git", "-C", str(ROOT.parent / repo), "archive", "--format=zip",
                        "--output=" + str(dst), rev], check=True)
    for name in ("LICENSE", "README.md", "THIRD_PARTY_NOTICES.md"):
        put(ROOT / name, "project/" + name)
    for dirname in ("src", "tests", "tools", "third_party", "docs"):
        for src in sorted((ROOT / dirname).rglob("*")):
            if not src.is_file() or "__pycache__" in src.parts:
                continue
            if src.suffix.lower() not in (".c", ".h", ".cpp", ".py", ".md", ".txt",
                                         ".ps1", ".java", ".cg", ".json", ".glsl", ".s") and src.name != "LICENSE":
                continue
            put(src, "project/" + src.relative_to(ROOT).as_posix())
    for name in ("sdk.py", "relink_release.py"):
        put(ROOT / "tools" / name, "tools/" + name)
    (kit / "READ-ME.txt").write_text(
        "LOCAL RELEASE RELINK MATERIALS - NOT A COMPLETE PUBLIC SOURCE OFFER\n\n"
        "Set REDEG_SDK_ROOT to the original softfp SDK. Run:\n"
        "  python tools/relink_release.py --output relinked\n"
        "Place replacement static archives under libraries/ and use --allow-modified\n"
        "to relink with a modified library. The baseline verifies the exact eboot hash.\n\n"
        "The pinned FFmpeg source archive and configuration are included. vitaGL's\n"
        "embedded revision is verified (74c5a4a); historical build flags still need\n"
        "confirmation. vitaShaRK and SceShaccCgExt source archives are candidates.\n"
        "Exact corresponding sources, build configuration and notices for all\n"
        "other linked SDK dependencies still require verification before publication.\n"
        "No original VPK, APK, game data, saves or original eboot is included.\n",
        encoding="utf-8")
    # Relink from the collected, relocated object files before making the archive.
    subprocess.run(["python", str(kit / "tools/relink_release.py"),
                    "--kit", str(kit), "--output", str(release / "relink-kit-check")],
                   check=True)
    output = release / "RE-Degeneration-relink-materials.zip"
    with zipfile.ZipFile(output, "w", zipfile.ZIP_DEFLATED, compresslevel=6) as z:
        for src in sorted(kit.rglob("*")):
            if src.is_file() and "__pycache__" not in src.parts:
                z.write(src, src.relative_to(kit).as_posix())
    print(output, output.stat().st_size, sha(output))


if __name__ == "__main__":
    main()
