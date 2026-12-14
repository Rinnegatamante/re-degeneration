"""Build a native softfp diagnostic, without bundling the Android game."""
import json
import os
import re
import subprocess
from pathlib import Path
from sdk import softfp_sdk
from build_overlay_shaders import build_overlay_shaders

root = Path(__file__).resolve().parents[1]
sdk, gcc = softfp_sdk()
ndk_header = Path(os.environ.get("REDEG_JNI_INCLUDE",
    "C:/Users/rinne/AppData/Local/Android/Sdk/ndk/27.0.12077973/toolchains/llvm/prebuilt/windows-x86_64/sysroot/usr/include"))
if not (ndk_header/"jni.h").is_file():
    raise FileNotFoundError("Set REDEG_JNI_INCLUDE to the directory containing Android NDK jni.h")
stage = os.environ.get("RDG_BUILD_STAGE", "loader_probe")
if stage not in ("loader_probe", "perf_stage", "extract_stage", "story_stage"):
    raise ValueError("Invalid RDG_BUILD_STAGE")
out = root / "build" / stage
out.mkdir(parents=True, exist_ok=True)
build_overlay_shaders(root, out)
flags = ["-O2", "-Wall", "-Wextra", "-mfloat-abi=softfp", "-mthumb",
         "-mfpu=neon", "-ffunction-sections", "-fdata-sections",
         "-I", str(root/"src"), "-I", str(root/"third_party/so_util"), "-I", str(out)]
ffmpeg = root / "build/ffmpeg-softfp/ffmpeg-6.1.3"
ffmpeg_archives = [ffmpeg / name / (name+".a") for name in
                   ("libavformat", "libavcodec", "libswresample", "libavutil")]
native_video = os.environ.get("REDEGEN_NATIVE_VIDEO", "1") != "0"
if native_video:
    if not all(p.is_file() for p in ffmpeg_archives):
        raise RuntimeError("Build the softfp FFmpeg dependency first: python tools/build_ffmpeg_softfp.py")
    flags.append("-DREDEGEN_NATIVE_VIDEO")
if os.environ.get("REDEGEN_PROBE_INPUT")=="1":
    flags.append("-DREDEGEN_ENABLE_PROBE_INPUT")
if os.environ.get("REDEGEN_VIDEO_PROBE")=="1":
    flags.append("-DREDEGEN_ENABLE_VIDEO_PROBE")
if os.environ.get("REDEGEN_AVC_PROBE")=="1":
    flags.extend(["-DREDEGEN_ENABLE_VIDEO_PROBE", "-DREDEGEN_ENABLE_AVC_PROBE"])
if os.environ.get("RDG_EXTRACT_TEST")=="1":
    flags.append("-DRDG_EXTRACT_TEST")
if os.environ.get("RDG_FAST_HUD","1")=="1":
    flags.append("-DRDG_FAST_HUD")
if os.environ.get("RDG_FAST_CLOCK","1")=="1":
    flags.append("-DRDG_FAST_CLOCK")
if os.environ.get("RDG_PERF")=="1":
    flags.append("-DRDG_PERF")
    if os.environ.get("RDG_S3E_PERF")=="1":
        flags.append("-DRDG_S3E_PERF")
    if os.environ.get("RDG_PERF_AB")=="1":
        flags.append("-DRDG_PERF_AB")
    if os.environ.get("RDG_PERF_AB_EXT")=="1":
        flags.append("-DRDG_PERF_AB_EXT")
if os.environ.get("RDG_S3E_DIRECT")=="1":
    flags.append("-DRDG_S3E_DIRECT")
sources = [
    "src/perf.c", "src/s3e_profile.c", "src/s3e_direct.c", "src/s3e_math.c",
    "src/apk_locator.c", "src/apk_locator_vita.c", "src/apk_reader.c", "src/dtrz.c", "src/data_prepare.c",
    "src/guest_loader.c", "src/guest_platform.c", "src/game_compat.c", "src/startlevel.c", "src/native_symbols.c", "src/path_map.c", "src/android_compat.c",
    "src/android_io.c", "src/android_runtime.c", "src/android_threads.c",
    "src/jni_registry.c", "src/graphics.c", "src/hud_textures.c", "src/gles_compat.c", "src/controller_core.c", "src/optional_input.c", "src/airplay_backend.c", "src/airplay_audio.c", "src/airplay_music.c", "src/airplay_input.c", "src/airplay_video.c",
    "third_party/so_util/so_util.c", "tests/vita_loader_probe.c"
]
if native_video:
    sources.append("src/video_software.c")
if os.environ.get("RDG_STORY_TEST")=="1":
    if stage!="story_stage":
        raise ValueError("Story test code is restricted to story_stage")
    flags.append("-DRDG_STORY_TEST")
    sources.append("tests/story_fixture.c")
objs = []
for name in sources:
    src = root / name
    obj = out / (src.stem + ".o")
    # Keep upstream warning policy separate from the new project code.
    warnings = ["-Wno-unused-value", "-Wno-sign-compare", "-Wno-unused-parameter",
                "-Wno-unused-variable"] if name.startswith("third_party/") else ["-Werror"]
    # Copy the isolated public JNI header rather than add the entire Android
    # sysroot to the Vita compiler's include search path.
    jni_dir = out/"jni_include"
    jni_dir.mkdir(exist_ok=True)
    (jni_dir/"jni.h").write_bytes((ndk_header/"jni.h").read_bytes())
    extra = ["-fno-short-enums", "-I", str(ffmpeg)] if name == "src/video_software.c" else []
    subprocess.run([str(gcc), *flags, *extra, "-I", str(jni_dir), *warnings, "-c", str(src), "-o", str(obj)], check=True)
    objs.append(str(obj))
elf = out / "loader_probe.elf"
libraries = ["zip", "z", "bz2", "lzma", "zstd", "crypto", "pthread", "kubridge_stub",
             "SceLibKernel_stub", "SceIofilemgr_stub", "SceSysmem_stub", "SceRtc_stub",
             "SceKernelThreadMgr_stub","vitaGL","vitashark","SceShaccCgExt","m","mathneon","stdc++",
             "taihen_stub","ScePower_stub","SceGxm_stub","SceDisplay_stub","SceShaccCg_stub",
             "SceSysmodule_stub","SceAppMgr_stub","SceCommonDialog_stub","SceKernelDmacMgr_stub",
             "SceVshBridge_stub","SceAppUtil_stub","SceCtrl_stub","SceTouch_stub","SceAudio_stub","SceMotion_stub","SceAvPlayer_stub"]
subprocess.run([str(gcc), "-mfloat-abi=softfp", "-Wl,-q,--gc-sections",
                *objs, "-Wl,--start-group", *([str(p) for p in ffmpeg_archives] if native_video else []), *["-l"+x for x in libraries],
                "-Wl,--end-group", "-o", str(elf)], check=True)
print("Linked native diagnostic:", elf)
readelf = sdk / "bin" / "arm-vita-eabi-readelf.exe"
attrs = subprocess.check_output([str(readelf), "-A", str(elf)], text=True)
if "VFP registers" in attrs:
    raise RuntimeError("Unexpected hard-float binary")
print("ARM attributes: softfp-compatible")
subprocess.run([str(sdk/"bin/vita-elf-create.exe"), str(elf),
                str(out/"loader_probe.velf")], check=True)
subprocess.run([str(sdk/"bin/vita-make-fself.exe"), str(out/"loader_probe.velf"),
                str(out/"eboot.bin")], check=True)
sce_sys = out / "sce_sys"
sce_sys.mkdir(exist_ok=True)
subprocess.run([str(sdk/"bin/vita-mksfoex.exe"), "-s", "TITLE_ID=RDGPRB001",
                "-d", "ATTRIBUTE2=12", "RE Degeneration loader probe",
                str(sce_sys/"param.sfo")], check=True)
inventory = json.loads((root/"analysis/guest_inventory.json").read_text())
names = set(re.findall(r"^\s*(?:SYMBOL|BIND)\((\w+)[,)]", (root/"src/native_symbols.c").read_text(), re.M))
required = set(inventory["required"])
report = dict(direct_candidates=sorted(names & required),
              missing=sorted(required - names),
              non_required=sorted(names-required))
(out/"symbol_coverage.json").write_text(json.dumps(report,indent=2)+"\n")
print("Direct native candidates:", len(report["direct_candidates"]),
      "of", len(required), "; missing:", len(report["missing"]))
