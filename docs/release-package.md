# Release package

The local VPK is generated at `build/release/RE-Degeneration.vpk`.
The original SFO is copied verbatim, so TITLE_ID is REDG00001, TITLE and
STITLE are RE Degeneration, APP_VER is 01.00, and ATTRIBUTE2 is 12.
All seven files below sce_sys are byte-identical to the supplied reference.
Installing the VPK on a retail Vita replaces the existing bubble of that ID.
No reference executable, APK, save or game data is shipped.

The packaged eboot is the previously tested ordinary softfp build:
`9e68a0bbf504ffd0bc860bf96a6ccb8dfe896b3397a78f781f265e89b224715b`.
The complete VPK SHA-256 is
`96d6aead9000d67ae3234f0c3223e8f0e909d3b1255abd23488fd194721a3171`.
The VPK manifest contains each member's hash and the original metadata.
The ZIP CRC check and byte-for-byte metadata verification passed.

## Device smoke test

The exact packaged eboot and SFO were extracted to build/release_stage and
launched via psp2run on the shared devkit under REDG00001. The first fixed
timing replay began while the intro was still running, so its map check
failed without a coredump. The retry waited for the menu before navigating.
Load Game / Select Autosave, checkpoint restoration, gameplay, opening the
PlaneEntrance map, and rewriting the save passed. The rewritten SHA-256
was d5b79ccd6d95623cfe252b68295a9cb23238754c6554998eef1604634f1e599f,
identical to the earlier ordinary reference and rebuilt runs.
The test closed its process and restored the previous saves.
Evidence: build/parity-device/20261214-203127-release-vpk-autosave-retry.
No installation over the user's existing bubble was performed; retail
VitaShell installation itself has not been tested.

## Source and relinking

The project's own code is MIT. Linked third-party libraries are not MIT
merely because the application code is. The link map confirms that
SceShaccCgExt (GPL-3.0) is present, in addition to the LGPL libraries.

The separate local archive
`build/release/RE-Degeneration-relink-materials.zip` contains the exact
application objects, project source, FFmpeg 6.1.3 source archive and
configuration, pinned/candidate dependency source snapshots, library
hashes, and a relink script. SDK libraries are supplied by the user or
replaced locally. A relink from the relocated object files using the
original softfp SDK reproduced the eboot byte for byte.

vitaGL's embedded revision is 74c5a4a; a source snapshot of that commit
is included. Its exact historical build configuration and the source
correspondence of vitaShaRK, SceShaccCgExt and other installed SDK
libraries have not all been verified. This is a working local relink
kit, not a complete public corresponding-source offer. Complete that
verification and applicable notices before public binary distribution,
and verify rights to the imported LiveArea artwork.

No public upload, commit or push was performed.
