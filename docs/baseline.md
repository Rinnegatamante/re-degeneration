# Resident Evil Degeneration reference baseline

## Acceptance criteria

The target is functional equivalence to the Vita loader release, including
its patches and game compatibility, graphics, sound, video, input, file
handling and error behavior. Byte-identical output is not required.
Upstream open-source components should be reused where appropriate.
Matching and decompilation are evidence for behavior, not a substitute for
differential tests. Publication rights for third-party code are separate.

## Local reference and tools

- Upstream: papilenote/vita-ports, commit
  9b5a722c150d5380a1c7ba8dcec7a3c69b3cb0a7.
- VPK: 942796 bytes, SHA-256
  a8d20b47b482ddb4b55eaed3c327dae57379c6a84a88e866932b397e3e331598.
- eboot: 553092 bytes, SHA-256
  914b725531ad47c3c6b393141d5b8183a7e10a62d2c4221921380a5637b1f83f.
- RX: 779348 bytes at 0x81000000; initialized RW: 6012 bytes at
  0x810d0000; BSS: 2412976 bytes. Module info: 0x810bd348;
  start: 0x81000cd4 (Thumb).
- All three compressed segments match zlib 1.3.1 level 9 exactly.
- VitaSDK: C:/vitasdk-soft, GCC 10.3.0, default softfp/Thumb/NEON.
  C:/vitasdk-softfp was requested but does not exist at baseline creation.
- Ghidra: 12.2, verified project analysis/ghidra_verified/re-degeneration.gpr.
- The locally supplied APK and its libjirobiodg.so and biohazard.s3e
  match the hashes in the reference README. No APK is needed for host tests.

## Reproducible workflow

Run from the project root:

    python tools/fetch_reference.py
    python tools/inspect_reference.py
    python tools/match_archives.py
    python tools/inspect_imports.py
    python tools/probe_vitagl.py
    python tools/test_locator.py

For a fresh Ghidra project, run tools/open_ghidra.ps1 followed by
tools/analyze_ghidra.ps1. The first script refuses to overwrite an existing
project; use the existing verified project on subsequent runs.

Python dependencies: pyelftools and PyYAML. Ghidra uses the existing local
JDK 25 installation. The host locator test uses the host GCC; all Vita
compilation uses the softfp SDK compiler resolved by tools/sdk.py.

## Verified progress

- 1245 unique archive signatures at 1020 distinct candidate addresses.
- 279 exact signatures at 212 distinct addresses.
- 334186 RX bytes (42.88%) covered by unique matched intervals, including
  masked relocation bytes. Exact intervals: 35070 bytes (4.50%).
  These counts are not source reconstruction percentages; RX includes data.
- 260 native imports from 29 libraries; 251 resolved by public NID database.
  Nine unresolved imports belong to kubridge and taiHEN.
- Ghidra mapped RX, RW and BSS and imported 1020 archive labels and 261
  import/entry labels without errors. Automated analysis catalog: 1609
  function entries, including possible false positives and incomplete bodies.
- Recompiled public vitaGL texture_callbacks.c using softfp GCC:
  O2: 15 exact function signatures; O3: 17; Os: 2.
  This is evidence for that translation unit, not a recovered global build.
- src/apk_locator.c implements the documented directory search order.
  src/apk_locator_vita.c uses native directory APIs and libzip to identify
  APKs with assets/biohazard.s3e. Both compile with softfp.
  Four host fixture cases pass. Actual archive enumeration and error behavior
  have not yet been compared against the reference on Vita.

## Open tasks

1. Verify loader function boundaries, identify so_util-derived code, and
   resolve native import names. Prefer public source rather than decompiling
   standard libraries.
2. Reconstruct APK extraction and path virtualization, then ELF loading,
   relocation, symbol resolution and initialization.
3. Inventory the JNI/Airplay compatibility surface and reference game patches.
   Implement and test each necessary behavior with traceable evidence.
4. Reconstruct rendering, input, audio, video, threading and persistence.
5. Link a complete native executable. Compare against the reference on the
   devkit and exercise startup, gameplay, transitions, saves and edge cases.

There is no complete executable or demonstrated gameplay parity yet.

For the latest Airplay bootstrap status and outstanding release gates, see loader-progress.md.
