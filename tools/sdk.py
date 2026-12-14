"""Resolve the project-local softfp VitaSDK; never select a compiler from PATH."""
import os
import re
import subprocess
from pathlib import Path

def softfp_sdk():
    explicit = os.environ.get("REDEG_SDK_ROOT")
    roots = [Path(explicit)] if explicit else [
        Path("C:/vitasdk-softfp"), Path("C:/vitasdk-soft")
    ]
    for root in roots:
        gcc = root / "bin" / "arm-vita-eabi-gcc.exe"
        if not gcc.is_file():
            continue
        flags = subprocess.check_output(
            [str(gcc), "-Q", "--help=target"], text=True
        )
        if not re.search(r"^\s*-mfloat-abi=\s+softfp\s*$", flags, re.M):
            raise RuntimeError(f"{gcc} does not default to softfp")
        return root.resolve(), gcc.resolve()
    raise FileNotFoundError("Set REDEG_SDK_ROOT to a verified softfp VitaSDK")
