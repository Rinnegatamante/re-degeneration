"""Host test of the source JNI runtime using the isolated NDK header."""
from pathlib import Path
import subprocess

root=Path(__file__).resolve().parents[1]
out=root/"build/loader_probe"
header=out/"jni_include/jni.h"
if not header.exists():
    raise SystemExit("Run build_loader_probe.py first")
exe=out/"jni_registry_test.exe"
subprocess.run(["gcc","-std=gnu11","-Wall","-Wextra","-Werror",
    "-I",str(root/"src"),"-I",str(root/"tests/host_include"),
    "-I",str(header.parent),str(root/"src/jni_registry.c"),
    str(root/"tests/jni_registry_test.c"),"-o",str(exe)],check=True)
subprocess.run([str(exe)],check=True)
