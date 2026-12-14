"""Compile the APK locator for Vita and run host-only logic tests."""
import subprocess
from pathlib import Path
from sdk import softfp_sdk

root = Path(__file__).resolve().parents[1]
sdk, gcc = softfp_sdk()
out = root / "build" / "locator"
out.mkdir(parents=True, exist_ok=True)
flags = ["-O2", "-Wall", "-Wextra", "-Werror", "-mfloat-abi=softfp",
         "-mthumb", "-mfpu=neon", "-I", str(root / "src")]
for name in ("apk_locator", "apk_locator_vita"):
    subprocess.run([str(gcc), *flags, "-c", str(root / "src" / (name + ".c")),
                    "-o", str(out / (name + ".o"))], check=True)
host = out / "apk_locator_test.exe"
subprocess.run(["gcc", "-std=c99", "-Wall", "-Wextra", "-Werror", "-I",
                str(root / "src"), str(root / "src/apk_locator.c"),
                str(root / "tests/apk_locator_test.c"), "-o", str(host)], check=True)
subprocess.run([str(host)], check=True)
print("Vita softfp objects compiled:", sdk)
