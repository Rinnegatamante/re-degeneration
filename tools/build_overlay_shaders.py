"""Compile the two specialized overlay fragment shaders offline."""
import os
from pathlib import Path
import shutil
import subprocess


def build_overlay_shaders(root, output):
    compiler = os.environ.get("REDEGEN_CGC") or shutil.which("psp2cgc")
    if not compiler:
        raise FileNotFoundError("Set REDEGEN_CGC to psp2cgc")
    lines = ["/* Generated from src/shaders; do not edit. */", "#pragma once"]
    for name, profile in (("overlay_v", "sce_vp_psp2"),
                          ("movie_f", "sce_fp_psp2"),
                          ("focus_f", "sce_fp_psp2")):
        src = root / "src/shaders" / (name + ".cg")
        target = output / (name + ".gxp")
        subprocess.run([compiler, "-profile", profile, "-O3", "-o",
                        str(target), str(src)], check=True)
        data = target.read_bytes()
        if data[:3] != b"GXP":
            raise RuntimeError(f"Invalid shader output: {target}")
        lines.append(f"static const unsigned char {name}_gxp[] __attribute__((aligned(16))) = {{")
        for i in range(0, len(data), 16):
            lines.append("    " + ",".join(f"0x{x:02x}" for x in data[i:i+16]) + ",")
        lines.append("};")
    (output / "overlay_shaders.h").write_text("\n".join(lines) + "\n", encoding="ascii")
