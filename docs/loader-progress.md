# Loader milestone: native Android ELF mapping

## Evidence

- The exact local APK contains the 431528-byte ARM ET_DYN library. There are
  146 undefined symbols, of which 136 have relocations. The library has
  3920 R_ARM_RELATIVE, two R_ARM_ABS32 and 135 R_ARM_JUMP_SLOT relocations,
  for 4057 total. It has no .init_array or DT_INIT. JNI_OnLoad is Thumb
  at relative address 0x238ed.
- The reference loader contains a contiguous 146-entry symbol/address
  table at 0x810a19cc. All 136 relocated imports occur in that table.
  Run tools/find_reference_bindings.py to regenerate the private report.
  The table is useful for targeted handler analysis, not a substitute for
  testing their behavior.
- MIT so_util is vendored at c4732373e33d808cd885dec3c2c75302cc4c739b;
  its license and source provenance are in third_party/so_util.
- The path translator at 0x8101bd34 was identified through Thumb
  disassembly (MOVW/MOVT string references). The implementation preserves
  documented package, sdcard, proc, APK, relative and device-path mappings.
  For a too-small destination buffer, our implementation fails rather than
  returning a silently truncated path. This deliberate safety difference
  needs an edge-case differential test.

## Earlier checkpoint (superseded by current status below)

- Native APK open, member lookup and bounded reads; SHA-256 validation of
  the two game members required by the reference README. Internal member
  hashes are checked even if the outer APK is re-signed.
- libzip uses an already open FILE source on Vita: zip_open(path) returned
  ZIP_ER_OPEN (11) on hardware while sceIoOpen and fopen succeeded.
- so_util loads and applies local ELF relocations. The external resolver
  validates the complete table before writing any external relocations.
  No guest entry point is called if any required import is unresolved.
- 72 of 136 required imports have candidate addresses. Of these, 26 were
  added after mapping the original table and inspecting small handlers.
  Some direct native candidates (especially free, whose reference has
  special arena handling) still require differential verification.
- The original 13 socket-related imports share an error handler setting
  newlib errno to 115 and returning -1. Environment and selected policy
  functions also follow inspected reference behavior. This is not a
  generic return-zero fallback.
- src/path_map.c is tested but is not yet wired into all file operations.

## Verification

Run:

    python tools/inspect_guest.py
    python tools/find_reference_bindings.py
    python tools/test_locator.py
    python tools/build_loader_probe.py

The host resolver fixture verifies atomic failure, ABS32 addends, Thumb
addresses and invalid symbol indexes. Path mapper: 16 reference-derived
cases and two error cases. Android compatibility: host checks pass.
All new native sources compile with warnings treated as errors.

The diagnostic build is build/loader_probe/eboot.bin, with its adjacent
sce_sys/param.sfo (ATTRIBUTE2=12). It is not a playable port.

On the shared Vita devkit, the corrected FILE-source build was run on
2026-12-08. Observed:

    REDEGEN PROBE: APK ux0:data/redegeneration/game.apk
    REDEGEN PROBE: mapped text=98000000 relocations=3922/135 JNI_OnLoad=980238ed
    REDEGEN PROBE: native candidates=46 missing relocations=90 status=-2
    REDEGEN PROBE: complete, guest not called

The app exited and only SceShell remained. The 72-candidate follow-up
build linked successfully, but the devkit was occupied by another
project when the follow-up launch was attempted. It was not interrupted.
The user-supplied APK was copied to ux0:data/redegeneration/game.apk.

## Earlier remaining work (historical)

64 required import names have no candidate binding yet. The highest
priority is the Android FILE object and descriptor ABI, including __sF,
then pthread structures, stat/time wrappers, dlopen/dlsym, memory arena
behavior, JNI registration and Airplay. Dynamic imports requested later
by the game are additional to these 136 relocation names.

The earlier prohibition on calling JNI_OnLoad is superseded by the verified
registration checkpoint below. Do not advertise gameplay parity.


## Current checkpoint: first playable level (2026-12-08)

- All 136 relocated Android import names bind successfully on Vita. This
  is link coverage, not proof of API equivalence. ABI wrappers for FILE,
  descriptors, stat, dirent, pthread/TLS, time, memory and Android logging
  are implemented; arena/realloc behavior and IO edge cases remain open.
- JNI registration matches the independent ARM execution oracle: version
  0x10002, six classes, 24 native methods. initNative and setViewNative
  return and request exactly 66 Java methods matching APK metadata. Host
  JNI registry tests for local frames, global refs, fields and arrays pass.
- Signature-guarded ARM cacheflush hook and whole-allocation RWX protection
  resolve the illegal syscall and subsequent prefetch abort. Allocations
  are rounded to 64 KiB; mprotect flushes rather than re-protecting owned
  executable subranges. The alternative to the reference's shared arena
  remains a compatibility implementation, not a byte-identical allocator.
- A 512 KiB arena inside the owning game thread's registered 2 MiB stack
  supplies small Airplay coroutine stacks. The Vita stack overflow is gone.
- The version-pinned dynamic image is identified by its signature. Three
  stereo fields are cleared on stereoStart (3/3 verified). A guarded
  default-language patch is applied, but Japanese story/difficulty text
  persists. Existing save choices have not been overwritten.
- Genuine game rendering on Vita: loading screen, 3D airport background,
  complete main menu, New Game and difficulty selection. The menu scene
  showed approximately 35 FPS in one PSVshell screenshot; this is not a
  benchmark or gameplay FPS claim. Probe-only touch replay selected New
  Game and Normal and reached the original story. One run presented over
  7,000 frames. The extended replay subsequently passed the Communications
  screen and reached the first playable area with original HUD, weapon,
  ammunition and virtual joystick. Movement replay changed Leon's position
  and triggered the next Communications tutorial. After closing that dialog,
  the screenshot shows Leon next to the ladder. PSVshell displayed 56-57 FPS
  at two sampled gameplay points (not a sustained benchmark). The run ended
  at its configured timeout after at least 9,240 swaps, not a reported crash.
  Aim events were injected, but successful aiming/firing was not established.
- vitaGL EGL/GLES lookup, software BGRA framebuffer presentation, front
  touch, provisional Android button events and real accelerometer input
  are implemented. The reference's synthetic stick/touch/HUD mapping is
  not yet reproduced. The HUD inspection did not establish valid controls.
- Mono PCM 44100 Hz initializes and native audio output starts. Music via
  dr_mp3/dr_wav is compiled. Audibility and music behavior remain unverified.
- AVPlayer video backend is implemented: signed pointer-valued handle
  correction, play/pause/resume/stop/status/position, audio worker and
  rotating presentation textures. Hardware run reached the intro but
  AVPlayer delivered zero frames. It proceeded into narrative; this is
  not successful playback. The guest-extracted intro was only 625,920
  bytes vs 4,439,665 bytes in the APK. Host FFmpeg decoded the original
  17-second MPEG-4 ASP video (480x270, 30 fps, 510 frames; AAC mono).
  The latest build reads the complete APK member, creates an exclusive
  temporary file, checks all writes, uses AVPlayer's native file path,
  and removes its own file on shutdown. Zero-frame termination no longer
  reports ordinary successful completion. The isolated probe verified the
  complete original movie still produces zero frames. FFmpeg conversion
  to H.264 baseline/AAC stereo is available locally via tools/prepare_video.py.
  The initial AVC test exposed physical-contiguous memory exhaustion from
  vglInitExtended. Reserving 32 MiB for AVPlayer using the documented vitaGL
  custom-threshold initialization fixed that allocation problem. The AVC
  probe decoded 486 frames, opened a 48 kHz stereo audio port, and rendered
  the actual movie on screen. The original ASP file still produced zero
  frames after the reserve change. The loader optionally uses the user's
  locally generated intro-rdg-avc.mp4 in the game data directory. Integrated
  New Game runs decoded all 510 frames and returned to guest audio/rendering.
  However, sampled integrated movie screenshots were black (the isolated
  probe showed the actual movie), so integrated movie composition is not
  yet verified. The story, airport cutscene with Leon, and Communications
  screen render on device; the longest integrated run exceeded 9,000 swaps.

### Evidence (local generated files only)

- build/loader_probe/airplay-rwx-whole-device.log
- build/loader_probe/airplay-stack-arena-device.log
- build/loader_probe/airplay-stereo-device.log
- build/loader_probe/airplay-visual-device.log
- build/loader_probe/boot-later.png and boot-latest.png
- build/loader_probe/new-game-after.png
- build/loader_probe/airplay-video-fixed-device.log
- build/loader_probe/post-intro-later.png and story-later.png
- build/loader_probe/airplay-video-asp-reserved-device.log
- build/loader_probe/airplay-video-avc-reserved-device.log
- build/loader_probe/intro-avc-probe.png
- build/loader_probe/airplay-gameplay-avc-device.log
- build/loader_probe/gameplay-check.png (Leon cutscene)
- build/loader_probe/gameplay-check2.png (Communications)
- build/loader_probe/airplay-first-level-device.log
- build/loader_probe/first-level-check.png (first playable area)
- build/loader_probe/first-level-movement.png (subsequent tutorial dialog)
- build/loader_probe/first-level-aim.png (changed player position)

### Remaining release gates

- Original ASP intro produced zero frames in native tests, AVC conversion
  worked in the isolated probe. Correct integrated movie composition and verify audibility,
  compare frame pacing and aspect ratio to the reference, and investigate
  the truncated guest extraction.
- First playable area and touch movement verified. Exercise aiming, shooting,
  full physical controls, menus, saves, transitions and later levels.
  Compare against the original port; full parity and end-to-end completion
  remain open.
- Complete reference-specific input/HUD translation, language behavior,
  JNI and GLES overrides. The 36 unresolved dynamic GLES names and software
  framebuffer path need further evaluation.
- Verify audio and music behavior, allocator lifetime and API edge cases.
- Audit source provenance and licenses, then package only loader code.
  No game data or original VPK is to be distributed. Not a completed port.

### Reproduction

Use the validated softfp SDK (C:/vitasdk-soft on this machine).

    python tools/test_locator.py
    python tools/test_guest_jni_oracle.py
    python tools/test_jni_registry.py
    python tools/build_loader_probe.py
    powershell -NoProfile -ExecutionPolicy Bypass -File tools/run_probe.ps1

For an isolated video probe, set REDEGEN_VIDEO_PROBE=1 before building;
clear it for the ordinary guest boot. REDEGEN_AVC_PROBE=1 tests the local
converted file instead. Run python tools/prepare_video.py with FFmpeg to
create build/loader_probe/intro-rdg-avc.mp4 from the supplied APK; copy that
file to ux0:data/redegeneration/intro-rdg-avc.mp4 for playback. The resulting
commercial video is local data only and excluded from source distribution.
For a touch replay, build with
REDEGEN_PROBE_INPUT=1 and create an optional device-local probe_input.txt
containing frame/action/x/y lines. Verified sequence: 1750 4 480 258,
1754 5 480 258, 1950 4 480 338, 1954 5 480 338. Remove the replay file after
use. Frame timing is sensitive to rendering and changes in game state.
The diagnostic build can append replay entries while running; every 120
frames the file is checked for an unchanged prefix, and only appended
entries are accepted. This code is omitted from the ordinary build. The
first-level replay used additional touch down/up pairs at 4000/4004 and
4400/4404 (920,45), 5100/5104 (37,510), followed by movement at 6240/6250/6390
(106,436 down; 106,378 move/up), and closing Communications at 7680/7684
(37,510). Exact frame timing is diagnostic, not game logic.

The guarded launcher requires a shell-only process list, rechecks before
launching, uses ATTRIBUTE2=12, and cleans up only its own title/path.
A historical PowerShell array matching bug was corrected; the shared
reservation race remains possible. An earlier video probe attempt returned DEVKIT_BUSY without launching. No reference or game binary was committed.


### Audio / controller / integrated movie follow-up

- Audio worker priority 0x40 now matches reference thread creation. Two
  alternating output buffers, format-change stop/restart, and JNI reference
  lifetime cleanup. The 48 kHz stereo output and 256-frame guest callback
  are retained. The integrated hardware run logged 62 complete 256-block
  windows (15,872 output blocks): maximum submission gap 11,470 us, zero
  gaps over 16 ms, two empty-queue observations at worker startup, maximum
  measured mix 686 us and guest generation 326 us. No audible validation is
  available; do not conclude that the reported distortion is eliminated.
- Common EGL/JNI presenter now owns movie compositing; texture unit 1 is
  disabled during the draw, depth writes disabled, framebuffer bindings
  saved, and the movie fits the native 960x544 surface. All 510 frames
  decoded and the game resumed. Integrated captures are not yet a visual
  parity pass: parity-intro.png is very dark and parity-intro-2.png is
  blurred relative to source. Investigate render state/texture coordinates.
- Corrected the UI manager's relocated double indirection. Live HUD logs
  now identify difficulty selection, Communications, gameplay actions and
  the pause menu. Analog controller replay (action 7, lx/ly in [0,255])
  uses the reference's center/radius, radial dead zone and movement slew.
  Action 8 accepts a 16-bit Vita button mask in x, y=0. The run reached
  9240 frames, showed Leon in a changed position, and opened pause with
  Start. Shoulder-button and Cross/Circle fallback lookup was refined
  after this run; aim hold, shooting, directional menu focus, repeat and
  later levels remain unverified. The replay is diagnostic only.
- The 36 absent dynamic GLES names are absent as exact NUL-terminated
  strings in the reference image and also absent from the linked vitaGL
  exports. Its resolver delegates GL names to vitaGL. This is static
  evidence of equivalent unsupported functions, not a full runtime
  differential; no synthetic no-op GL functions were added.
- Reference getLocale returns ja_JP. Existing saves were not reset or
  modified to force language, and the default-language patch is retained.
- Host APK locator, ARM JNI oracle and JNI registry fixtures passed.
- Evidence: build/loader_probe/parity-audio-video-input-device.log,
  parity-intro.png, parity-intro-2.png, parity-analog-movement.png.
  Devkit replay and temporary converted movie were removed. The device
  was released; another project's application was observed afterwards.
- Sustained 60 FPS is a subsequent optimization target, not a claimed
  result or a substitute for functional parity. No performance tradeoff
  (resolution reduction, skipped rendering or dropped audio) was added.


### Integrated movie and physical controls follow-up

- User confirmed that the previous audio fix sounds correct; mixer and
  worker scheduling were not changed in this follow-up.
- Replaced inherited fixed-function overlay drawing with separate,
  precompiled movie and focus shaders, dedicated VAO/VBO and restored
  guest graphics state. The original clip-space aspect-fit movie and
  pulsing yellow menu focus border are reproduced without a runtime
  shader compiler. The build requires psp2cgc on PATH or REDEGEN_CGC.
- Fixed-function comparison captures showed essentially flat colors.
  The dedicated movie shader displayed the correct scenes: three
  downsampled/cropped RGB captures matched nearest source frames 75,
  192 and 375 with mean absolute channel errors 8.71, 5.41 and 0.67
  respectively (not pixel-identical, and not a direct original-port
  screenshot differential). All 510 frames decoded and gameplay resumed.
  This still uses the local AVC conversion, not native ASP playback.
- Live menu navigation uses ordered guest HUD rectangles, wraparound,
  350 ms initial/120 ms repeat, and timed synthetic touches. Added
  R aim/exit, Cross fire hold, contextual L/Circle/Start/Triangle actions.
  Diagnostic replay verified difficulty selection with D-pad/Cross,
  aim HUD entry/exit, visible laser during Cross, opening the map with
  Start, leaving menus and progressing through the first area. No
  enemy damage/kill, full control matrix, save/reload or later chapter
  completion has been verified. Several fallback input paths remain
  approximations of the reference state machine.
- Hardware: first follow-up run reached 9120 logged frames; second 7440
  with no reported crash. The second run logged one 55.279 ms audio
  submission gap during movie playback (otherwise typically ~11 ms);
  no audible assessment of that isolated event. No 60 FPS guarantee.
- Evidence: build/loader_probe/parity-focus-aim-device.log,
  parity-shader-device.log, parity-shader-captures.json and
  parity-shader-{menu,fmv1,fmv2,fmv3,aim,fire,pause,move}.png.
  Own application exited; temporary replay and converted movie removed.
- Further static parity gap: reference glTexImage2D at 0x8100978c
  hashes selected HUD texture uploads and has asset-specific touchicons
  and action glow rewrites (hashes 0x08af24c0, 0x4a928a27, 0xe2605969,
  0x89a1d273). These rewrites are not implemented yet; current HUD
  still includes mobile touch icons. Other reference-specific GL
  wrappers, complete localization, original ASP handling, saves and
  later levels remain open. No original executable or commercial
  asset was included in source changes.

## Exact HUD atlas and native MPEG-4 checkpoint

- Reimplemented the four reference texture cases (FNV-1a hashes 89a1d273,
  4a928a27, e2605969, 08af24c0), preserving the original atlas cells not
  modified by the port. The 24 prompt cells, localized bitmap lettering,
  action thumbnails, native button symbols and glow are procedural.
  Positive mip levels follow the reference's generate-on-level-1 rule.
  The five language variants refresh from the live options object.
- tools/test_hud_oracle.py runs the reference ARM functions locally with
  Unicorn, using synthetic input: all 15 atlas cases (three fixtures,
  five languages) compare exactly over 524288 bytes each, and the glow
  compares exactly over 49152 bytes. The local reference is required;
  it is not included in the repository or emitted by the test.
- Hardware: all four original texture hashes recognized, exact atlas
  visible on the AIM/KNIFE and communication prompts. Actual controller
  packets via psp2ctrl playback (tools/device_controller.py) now exercise
  title menu, difficulty, chapter selection, movement and map, without
  the in-process replay facility. Previous integrated run reached 11160
  logged frames; no crash was observed. Chapter 1 loaded through LOAD GAME
  after process restart and reached controllable Leon. Autosave/CONTINUE
  was unavailable in the test save, so checkpoint resume and later-level
  completion remain unverified. The game created/replaced test save slots;
  the original savedata2.i3d was restored byte-for-byte, and the generated
  save archived locally in build/loader_probe/save-parity-after.i3d.
- Native movie: the actual APK contains a 4439665-byte, 480x270 MPEG-4 ASP
  30fps stream with AAC-LC mono 44100Hz. The new optional software decoder
  (src/video_software.c) uses pinned LGPL FFmpeg 6.1.3, cross-built for
  softfp with ARM NEON. Separate decoder/audio workers and bounded rings;
  uploads remain on the game thread using the existing four movie textures.
  No GPU hard sync or readback introduced. The game audio backend is unchanged.
  Converted AVC remains a supported optional user override.
- Build the decoder dependency once with python tools/build_ffmpeg_softfp.py
  (MSYS2 and the verified softfp SDK; pinned tarball hash). No global SDK
  changes. Build with python tools/build_loader_probe.py. The optional
  REDEGEN_NATIVE_VIDEO=0 switch retains the earlier AVPlayer-only build.
  FFmpeg and its caller explicitly use 32-bit enums; the legacy SDK emits
  mixed enum-size link warnings. The wrapper boundary exchanges only
  pointers, integer scalars and byte buffers, and no FFmpeg structs cross
  into other translation units. ARM attributes checked for softfp.
- Native video isolated test: 510 decoded, 510 presented, 0 drops,
  816971 PCM frames, 0 audio underruns, 0 empty video polls, max measured
  decode 9091us. Initial first-draw stall fixed by warming the first
  frame/overlay before starting audio and presentation clock.
  Integrated New Game: 510 decoded/presented, 0 drops/underruns/errors,
  max measured decode 9604us, max presentation gap 40968us. Returned
  to subsequent 3D cutscene and communication screen. Video audio output
  verified numerically, not by listening. No temporary movie remained.
- Evidence: parity-exact-hud-device.log, current-exact3.png,
  native-mpeg4-warmup-device.log, integrated-native-newgame-device.log,
  integrated-native-intro.png, integrated-native-gameplay.png,
  integrated-native-video-save-device.log, integrated-chapter-select.png,
  integrated-progress3.png, integrated-map.png (all in build/loader_probe).
- Host locator, JNI_OnLoad ARM oracle, JNI registry and HUD oracle tests
  passed. Final native executable rebuilt with no input or video probes.
- Release gates still open: direct original-port comparison for remaining
  GL clear and draw-derived action tracking, complete controller matrix,
  live language setting persistence, actual autosave/checkpoint reload,
  enemy damage/kill and full campaign traversal, stable 60 FPS profiling.
  Do not equate exact atlas bytes with complete executable parity.
- LGPL dependency source and corresponding build/relink inputs must be
  offered with any binary release, alongside vitaGL and other required
  notices. FFmpeg source archive is retained locally, with the documented
  build recipe; no original game assets or reference executable are added.

## GLES and controller follow-up (2026-12-08)

- `gles_compat.c` reproduces the reference float color override and atlas
  draw classification from the original ARM wrappers. The live wrapper
  records guest texture/vertex/UV state, validates readable client arrays,
  and publishes up to 24 recognized prompts at swap. Native game-owned
  rectangles remain the primary controls; the atlas-based L/Circle/Start
  contacts are the fallback when the guest HUD manager is unavailable.
  Directional HUD actions now suppress the synthetic joystick where the
  reference routes directional presses to selection controls.
- Clear policy ignores stencil-only clears, enables depth writes when the
  reference requests a depth clear, and respects RGBA color masks. Partial
  masks use the existing precompiled quad shader instead of the optimized
  native clear. The rare partial-mask render/state path is not yet a
  pixel-level differential on hardware.
- The guest's specific packed menu colors are corrected by following the
  relocated hierarchy (reference 0x810088e8..0x810089e8), checking each
  pointer, count, vtable and writable range before changing known colors.
  AppUtil initialization mirrors reference boot for prompt locale queries.
- `tools/test_gles_oracle.py`: 400 float color cases, 162 atlas classifier
  fixtures, 128 clear mask combinations and 16 packed menu-color pairs
  matched the pinned ARM reference. Native GL calls are stubbed for this
  test; it validates decisions and data, not full rasterization. Locator,
  JNI registration/registry and all 16 HUD texture fixtures passed again.
- On the devkit, changed Japanese to English through Options/Language,
  loaded Chapter 1, advanced past the communication sequence, navigated
  by analog and map, interacted with the locked door, opened the unlocked
  north door, entered the adjacent room and collected a Green Herb.
  The English inventory screen displayed GREEN HERB(2). Evidence under
  build/loader_probe: dec8-gameplay.png, dec8-open.png, dec8-transition.png,
  dec8-room2-map.png, dec8-item-get.png and dec8-inventory.png. Observed
  gameplay screenshots were approximately 54–58 FPS. No crash observed.
  This is actual controller playback, not a guest state injection.
- The language choice changed the 20,000-byte save in four positions,
  including offset 0x46fe (5 to 0). That proves disk writes, but a fresh
  process must still load the saved preference before claiming round-trip
  persistence. The packed widget correction and AppUtil startup were
  added after the initial gameplay pass and require a subsequent smoke
  test. Enemy combat, checkpoint resume and later campaign progression
  remain release gates. Full controller behavior and visual parity are
  not certified by the synthetic GLES tests alone.
- The device was occupied by other titles on three successive attempts
  to relaunch, including a 120-second idle wait. The modified English
  save was archived as build/loader_probe/dec8-save-english.i3d and the
  original restored with its original SHA-256 verified. The last build
  (without input/video probes) passed compilation/link and softfp checks;
  its new packed-widget and AppUtil changes have not been run on hardware.

## Controller and data-preparation milestone (2026-12-08)

- Non-probe restart with the archived English save confirmed language
  persistence after a complete process exit and restart. Load Game / Select
  chapter 1 enters gameplay. AppUtil and the widget color patch are now
  hardware-smoke-tested (dec8-persistence-final-device.log, screenshots
  dec8-restart-*). Autosave remains unavailable at the initial checkpoint;
  no successful checkpoint resume is claimed.
- Direct A/B was attempted with the exact reference VPK and SFO ATTRIBUTE2=12.
  Reference extraction reported 25 of 47 new files, then its boot failed in
  _sceKernelLockLwMutex (STOP_REASON_SYSCALL_ERROR_CRITICAL_USAGE,
  0x80028181). The reference binary was not patched. A frame-by-frame
  gameplay comparison is blocked by that observed reference startup failure.
- New controller_core.c uses a platform-independent state machine based on
  reference 0x8101a804 / 0x8101a2d0. The host oracle executes the original
  ARM routine in Unicorn, replacing only platform I/O. 4,096 sampled analog
  cases match bit for bit and 11 event/focus traces (89 ticks) match exactly.
  This is fixture coverage, not exhaustive state-space equivalence.
- airplay_input.c now uses that tested core, rather than the previous
  provisional Android-key fallback. Square emits three synthetic 25 m/s^2
  Y-axis acceleration samples with Z=9.81 at a 16 ms interval, matching the
  reference callback. Movie touch-down requests deferred skip; skip handling
  has not yet been individually exercised on hardware. Optional reference
  keypad and scripted-input marker modes remain incomplete.
- Hardware controller rewrite: Start opens main menu; D-pad selects Load
  Game and Select chapter; X confirms; Circle advances past communications;
  analog movement and rotation work in the first playable room. Screenshots
  dec8-controller-*; log dec8-controller-rewrite-device.log. No crash during
  this test. Combat outcomes, shake QTEs, ladder interaction and later
  checkpoints still need live gameplay coverage.
- main.dz DTRZ parser and LZMA1 pre-extraction now implemented. The source
  archive is hash-pinned and all output names, sizes, bounds and properties
  are validated. Cache entries are reused by size; noextract bypasses the
  optional cache; insufficient storage or errors fall back to packed data.
  Files are staged in .part with recovery of existing mismatched entries.
  The localized first-run UI uses a procedural bitmap font, not a pixel-
  identical recreation of the reference font.
- tools/test_dtrz.py validates all 47 files (57,976,257 bytes) against the
  original extracted cache. Nine malformed inputs are rejected. Native
  softfp extraction in a separate test directory generated all 47 outputs
  byte-identically (26,717 ms measured extraction); the isolated test
  directory was removed. Normal build detected all 47 cache files already
  present and proceeded without rewriting them (23 ms after archive read).
  See dec8-extract-device.log and dec8-final-cache-device.log. The extraction
  test binary remains separate in build/extract_stage; ordinary build has no
  extraction or input probe macro.
- Re-ran exact controller, GLES (400 colors, 162 atlas classifiers, 128 clear
  masks, 16 packed menu colors) and archive tests. Current build still
  resolves 136/136 direct imports and uses verified softfp SDK. Linker
  reports existing mixed enum-size warnings for FFmpeg archives; the FFMPEG
  consumer is built with matching -fno-short-enums.
- Original savedata2.i3d was restored byte for byte, SHA-256
  7e3677ceb0dffc063c03c954942cecfeaa1cd9599ef4007cddb6bead35e226b9.
  Native data-cache tests did not modify the original cache. No original
  VPK, APK or extracted game data is part of the source tree to distribute.
- Remaining release gates: direct reference gameplay comparison, all
  combat/control edge cases, full chapter and checkpoint progression,
  actual autosave resume, complete campaign, and performance optimization
  only after functional parity. Do not equate exact tested traces with
  certified game completion.
- Final ordinary build booted with the existing cache, reached the main menu
  and New Game difficulty selection, and was closed by its test timeout.
  The New Game menu temporarily removed the old save; the original backed-up
  file was immediately restored and SHA-256 verified. Actual movie skip,
  selected difficulty and campaign completion remain untested. Another title
  has since acquired the shared devkit; no test process of ours remains.

## Performance pass: CPU-bound native game (2026-12-08)

- Instrumented game-thread frame intervals, draw calls, state changes,
  HUD, memory validation, buffer/texture uploads, GPU synchronization,
  presentation, guest clock calls, scheduler yield, mutex waits and CPU
  runClocks. Profiling builds are isolated in build/perf_stage; ordinary
  build has no profiler or A/B switches. Use RDG_BUILD_STAGE=perf_stage,
  RDG_PERF=1 and RDG_PERF_AB=1 (HUD A/B) or RDG_PERF_AB_EXT=1 (extended).
  tools/run_probe.ps1 -PerfTest launches the isolated profiling build.
- First profiling run (500 MHz ARM, 222 MHz GPU) observed 20-28 ms slow
  scenes and ~0.13 ms swap cost; a kernel DABT occurred when loading a
  chapter, before the performance changes. The device recovered; subsequent
  A/B runs were at 444 MHz ARM and 222 MHz GPU. Compare only within the
  same clock setting. No clock changes, reduced resolution or skipped frames.
- Combined HUD ready/count discovery and added a scoped, permission-checked
  memory-block range cache, invalidated on every traversal. 500 range
  lookups and permission/boundary/eviction tests pass. Same-menu A/B:
  960 baseline frames at 23.593 ms / 42.386 FPS vs 840 optimized frames
  at 22.846 ms / 43.771 FPS, 76 draws per frame, 322k-325k indices per
  120 frames. HUD time 819.77 -> 49.46 us/frame; map calls 15496 -> ~256
  per window. Median of window p95 values 25 -> 23 ms. No visual changes.
  Raw logs: dec8-perf-ab-device.log; reproduce using tools/parse_perf.py.
- Exact timer fast path: 32-bit constant division for early elapsed time,
  pre-split wallclock offset, full signed fallback. 6,000,036 exact host
  comparisons; native profile clock cost ~2.12 -> 1.40 us/call. No meaningful
  independent menu FPS change. Busy-poll periods have much higher clock
  counts but are not proof that speeding the clock will speed the game.
- Extended test showed zero guest sync, upload and memcpy/memset calls in
  the stable menu. ~21.43 ms game-thread run time per 22.72 ms frame, so
  this scene is dominated by native CPU work rather than present waiting.
  The affinity experiment could not restore its original implicit mask;
  its affinity comparison is INVALID. Corrected profiler establishes an
  explicit baseline and preserves the actual mode on failed transitions;
  corrected diagnostic build compiled but not yet run. Do not promote
  affinity or memory-copy variants. No glFinish behavior changed.
- Locally decompressed the user's pinned S3E to analysis/s3e-unpacked.bin
  (1,660,600 bytes; SHA256 66b4987fbc419be8b4c91e0d0ee1f57fd8cb40771e92ee7c38658b799fb5e5fd).
  This is private analysis input, not a distributable dependency. Native
  game CPU hotspots still need PC-level profiling before optimization.
- Default ordinary build enables only the HUD cache and exact timer fast
  path. Both can be disabled independently with RDG_FAST_HUD=0 and
  RDG_FAST_CLOCK=0. Softfp build and all 136 native candidate imports pass.
  Native release smoke test reached live 3D attract scenes without a crash;
  full gameplay regression and sustained 60 FPS remain open. No claims
  about full campaign performance. Original save verified after test.

## S3E native arithmetic and direct A/B (2026-12-09)

- Identified Q12 vector/matrix routines at image-relative offsets 0x4648,
  0x4828, 0x46c0, 0xd8c, 0x46e4 and 0x4700; software 64-bit multiply
  at 0xabc6c. Added native ARMv7/NEON implementations in src/s3e_math.c.
  Preserve 32-bit wraparound before Q12 shifts, exact intermediate
  truncations and original cross-product wide-branch selection.
- Reconstructed Q30 quaternion multiply (0x160e8) and vector rotation
  (0x161ec), preserving each original 64-bit intermediate and shift.
  The softfp ARM/NEON Unicorn oracle passed 14,600 exact comparisons,
  including aliased outputs and extreme signed inputs. Reproduce with
  python tools/test_s3e_math.py; original S3E stays private/local.
- RDG_S3E_PERF=1 and RDG_PERF=1 enable 13 guarded entry trampolines,
  sampled function timings and alternating original/optimized windows.
  Stable menu: ~3868 dots, 1019 vector adds, 1144 software 64-bit
  multiplies, 638 internal forward copies per frame. Profile timing
  includes instrumentation and nested calls, so not exclusive CPU time.
  Instrumented A/B 24.687 -> 24.472 ms/frame; raw dec9-s3e-ab-device.log.
- RDG_S3E_DIRECT=1 with RDG_PERF=1 enables the direct replacement test
  controlled by flags 9 (off) and 137 (on), without per-call profiling.
  All 11 entries matched guarded signatures before patching; no guest
  runtime unhook. Build with RDG_BUILD_STAGE=perf_stage. tools/bench_s3e.py
  runs two exclusive device sessions, selects the menu with Start, filters
  equal-draw/near-equal-index windows, closes its title and removes its
  temporary flag file. Existing marker is not overwritten. Use fresh log
  names if repeating the script. Baseline 600 frames, 23.447 ms, 42.649 FPS;
  optimized 600 frames, 23.095 ms, 43.299 FPS; both ARM 444/GPU 222 MHz,
  76 draws/frame. Median window p95 24 -> 23 ms. Gain 0.352 ms / +1.52%
  FPS, not sufficient for 60 FPS. Logs dec9-s3e-direct-9.log and
  dec9-s3e-direct-137.log. Only title/attract/menu exercised, not campaign;
  no full screenshot or audio parity claim. Retain direct changes as
  opt-in until gameplay regressions and individual contribution testing.
- Ordinary eboot unchanged (SHA256 6570e075078a96302e33341c34b561c54807c7f0d18f21551918923a57bb4a45).
  Main residual cost remains in native game logic/geometry, not swap.
  Future targeted work should measure whole visibility/animation loops
  and optimize batches rather than assume replacing tiny routines will
  recover the remaining ~6.43 ms/frame. All direct tests closed.

## Exact original/rebuilt comparison (2026-12-10)

- Ran exact reference eboot SHA256 914b725531ad47c3c6b393141d5b8183a7e10a62d2c4221921380a5637b1f83f and ordinary rebuilt eboot SHA256 6570e075078a96302e33341c34b561c54807c7f0d18f21551918923a57bb4a45, sequentially on shared devkit, no debugger. Both reached 3D attract and main menu. Reference still emits critical usage errors from invalid lwmutex lock/unlock, but these did not stop non-debug run. No reference patch. Added -NoDebugger to run_probe.ps1; SFO checks unchanged.
- Original main menu log (dec10-original-compare.log): repeated 120-frame windows ~47.9 FPS, corroborated by overlay samples 48 and 46. Rebuilt ordinary eboot: seven consecutive PSVshell overlay samples 45 FPS. Matched title logo/scene via template correlation >0.999 and discarded attract samples. Raw screenshot PNGs and sample timestamps in build/compare-dec10; script tools/compare_fps_capture.py. ~6% rebuilt FPS deficit / ~1.35ms approximate frame-time difference. These are preliminary measurements, not a full frame-time trace or campaign benchmark. Original disassembly requests ARM 444/GPU 222/bus 222/XBAR 166; current frequencies of both title IDs were not independently read during this run. Previous instrumented rebuilt build measured 444/222/222/166. Cannot rule out a per-title PSVshell override in this particular comparison. No performance code changes in this pass. Both apps closed and save backup verified/restored.

## Optional input compatibility (2026-12-14)

- Implemented the reference's `ux0:data/redegeneration/autotap.txt`
  and `keypad` marker in ordinary builds (no diagnostic macro).
  Recovered reference parser 0x8101a680, scheduler/keypad 0x8101a804,
  Android key bridge 0x8100679c and guarded HUD patch at 0x810073ce.
  Script scheduling is file order, up to 256 events, one serialized tap/key
  contact, eight concurrent button/stick holds, default duration 120 ms.
  Invalid, out-of-range or overflowing input is rejected rather than
  reproducing unchecked scanf conversions. Timing starts at input init;
  actual input polling is gated by the existing game-ready state.
- Keypad uses the five reference masks and 204..208 guest key codes, with
  strict analog thresholds <96 and >160, and only emits transitions.
  Its direct key/lock/unlock entry points are offsets in libjirobiodg.so
  (0x3e9b0, 0x335ec, 0x335c8), not offsets in the S3E image. Signatures
  are checked before use. The three version-guarded S3E HUD patches are
  at 0x8b37e, 0x548be and 0x548a6; instructions are replaced with Thumb
  NOPs only when the expected bytes match, followed by cache maintenance.
- tools/test_controller_oracle.py passed all prior 4,096 analog cases and
  89 controller ticks, plus 9 exact keypad ticks and 46 exact scripted
  input ticks against the original ARM routine in Unicorn. The local
  pinned S3E fixture confirms exactly three changed HUD instructions and
  no other bytes. Host parser fixtures cover malformed events, comments,
  defaults, capacity and integer overflow. These tests stub guest key
  delivery and platform I/O; they do not prove gameplay or hardware timing.
- Re-ran locator, JNI registration/registry, GLES and HUD oracle tests
  successfully. DTRZ test requires a local reference cache (previous 47/47
  result remains valid; this pass did not re-run the full extraction
  differential). Softfp native build linked with all 136 native candidates.
- Added tools/test_optional_input_device.py for paired original/rebuilt
  marker tests, SFO/title validation, exact-process capture, save backup
  and restoration. First original launch reached GL init but the early
  screenshot could not be captured. The rebuilt launch loaded 8 script
  events and reached accelerometer initialization; another project then
  acquired the devkit before the planned transitions. Both saves were
  restored byte-for-byte, SHA-256
  7e3677ceb0dffc063c03c954942cecfeaa1cd9599ef4007cddb6bead35e226b9.
  See build/optional-device-20261214-180415 and -180444.
  A further 180-second stable-idle wait for the keypad test timed out
  while YGOLE0005 was active. Keypad delivery, movie skip, combat, QTEs,
  actual checkpoint restore, campaign traversal and visual A/B during
  gameplay are still open release gates.
- Added README.md with setup/build instructions, optional controls,
  rationale attributed to the vitaGL maintainer, credits and binary release
  license requirements. No release VPK, license selection for new code,
  publication or redistribution of the reference/game data in this pass.

## Hardware A/B campaign-entry and input validation (2026-12-14, continued)

The reference and rebuilt eboots were exercised on the same devkit using
the same APK, English save fixture and native controller packets. Raw
logs, captures, input traces and save snapshots are under the ignored
`build/parity-device/`, `build/optional-device-*` and
`build/campaign-matrix-*` directories. No proprietary inputs or generated
screenshots are distributed.

### Changes

- Implemented the reference's additional `startlevel.txt` development
  marker, including its optional named spawn. The pinned New Game code
  and all three relocated pointers/target strings are validated before
  changing them. Host fixture `tools/test_startlevel.py` verifies both
  pointer-patch paths and seven signature-failure cases.
- Matched the reference keypad branch's early return before physical
  touchscreen polling. Scripted touchscreen events remain supported.
- Added `tools/test_controller_matrix.py`: 146/146 exact controller
  traces across observed menu, gameplay, aim, map, communication,
  cutscene and fallback layouts, in addition to the prior 4,096
  analog cases and 89 baseline controller ticks.
- Added `tools/test_optional_parser_oracle.py`: 9-event and 256-event
  fixtures execute the reference ARM parser and compare its complete
  event records against the rebuilt parser. Valid records match exactly;
  unsafe/overflowing records are deliberately rejected by our parser.
- Added interactive and batch hardware harnesses with continuous
  controller sequences, screenshot-based map/QTE verification, coredump
  detection, exact-process shutdown and backup/restoration of every
  existing save slot. New test-created save slots and movie temporaries
  are removed. A map template initially rejected the small cargo-room
  map because it has no zoom-out button; both actual captures were
  verified against the header/floor strip/footer and the harness was fixed.

### Results

- All eleven story entry points from the pinned game's missionSkip
  configuration were exercised on both eboots (chapter 1 through actual
  Chapter Select; other entry points via the original New Game level/spawn
  marker). All reached their map without a coredump in normal mode. This
  is scene-entry coverage, NOT a completed story playthrough: the marker
  does not set the mission/sub-mission state.
- Excluding only the 330x85 PSVshell rectangle, maps at entry points
  1, 2, 3, 6, 7, 8, 9 and 11 are exactly identical across the two
  executables (494,190 compared pixels per image). Entries 4, 5 and 10
  are respectively 99.246%, 99.999% and 99.999% exact. The chapter 4
  map difference has MAE 0.4903/255. The other two have MAE 0.0007 and
  0.0012/255. These are capture comparisons, not general proof of all
  animated rendering.
- In the actual chapter-1 movement comparison, 95.160% of pixels are
  identical and 99.453% differ by at most five channel values; MAE
  0.1285/255. Infirmary movement/knife captures have MAE 0.2439 and
  0.2285/255. Larger errors in some animated captures reflect unmatched
  camera/animation phases; no blanket pixel-perfect claim is made.
- Real hardware combat in infirmary on both eboots exercised aim,
  firing/ammo consumption, knife mode, enemy encounters and grab QTEs.
  The controlled QTE harness recognizes the actual shake prompt and
  sends the same Square burst. Original recovered in
  `20261214-191421-original-qte-controlled`; rebuilt recovered in
  `20261214-191912-ours-qte-controlled`. An earlier rebuilt attempt
  timed out just after detecting the prompt; the harness now grants
  a separate response window once the prompt is seen. Rebuilt player
  death and in-game Retry were also observed.
- Native MPEG4 movie playback followed by scripted touch skip is
  confirmed on hardware in the rebuilt port. In the corresponding
  original runs, the original AVPlayer reports inactive after ~25 ms
  and the game continues without the movie. Do not reproduce this
  defect as a parity requirement. The existing converted intro cache
  was present on the device.
- All five keypad mappings (204..208) produced down/up callbacks in
  the rebuilt port on hardware, with all three HUD patches applied and
  no coredump. The original coredumped twice in keypad mode, including
  a later test before physical keypad input. A complete behavioral
  comparison of the optional keypad gameplay mode is therefore blocked;
  direct callback delivery alone does not establish that the game acts
  on every key. Standard touch/controller mode is unaffected.
- The paired normal-mode runs wrote byte-identical save snapshots and
  did not expose extra missing dynamic symbols or unimplemented JNI
  calls in our build. Actual checkpoint persistence is still not
  demonstrated. Attempts at `vip Crank_Respawn` and
  `staffarea keyCardSpawn` reached gameplay, but did not satisfy the
  story conditions for creating a checkpoint; the marker alone is
  insufficient. Do not mislabel these settings/initial-state files
  as completed autosaves.
- Cross-loading the real files produced during the chapter-4 A/B run
  succeeded in both directions via Load Game / Chapter Select, reaching
  gameplay and the map. The resulting savedata2.i3d is byte-identical
  (SHA-256 b108e1bbb62889daeebef2bf0f76fa32b4f9bce568aa25a46e9ff8003f0ae8a8).
  See the two cross-save runs. This demonstrates save-file interoperability,
  not restoration of a naturally created mid-mission autosave.
- Final report: 14 paired runs; every paired save restoration verified,
  and no additional missing dynamic symbols or unimplemented JNI calls.
  The original pre-test savedata2.i3d was restored byte-for-byte; the
  duplicate test-created savedata1.i3d and leftover test movie were removed.
  No markers remain and the devkit is idle.

The complete normal-mode A/B evidence report is generated with
`python tools/report_device_parity.py`. Final softfp development build:
`build/loader_probe/eboot.bin`, SHA-256
`9e68a0bbf504ffd0bc860bf96a6ccb8dfe896b3397a78f781f265e89b224715b`.
All 136 required native import candidates resolve; the existing FFmpeg
mixed-enum-width linker warning remains.

Remaining release gates: a natural checkpoint creation and resume in both
directions, a complete end-to-end campaign including all mission
transitions/boss outcomes, and further validation of the optional keypad
mode. These are not closed by the entry-point matrix.
