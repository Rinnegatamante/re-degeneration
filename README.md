# Resident Evil Degeneration Vita

This is a native wrapper/port of Resident Evil Degeneration for the PS Vita.

The port loads the Android ARM executables from a legally obtained copy of the
game, resolves their imports with native Vita functions and provides the
Android/Airplay services they need, including graphics, audio, video, input and
filesystem access. The game code runs natively on the Vita, rather than inside
a CPU emulator.

## Why does this port exist?

This project is a reverse-engineered reimplementation of an earlier closed-source
PS Vita port of the same game distributed in violation of vitaGL's LGPL license:
the corresponding library sources and means to relink the application with a modified
version of the library were not made available, and the original port's author refused
requests to bring the distribution into compliance.

This project aims to provide an open-source, functionally equivalent
alternative that respects the licenses of its dependencies and allows the
community to study, build, modify and improve the port.

No proprietary game executable, original port binary or game assets are
distributed with the source code.

## Notes and Tips

- The supported Android version is **1.00.03** (package
  `jp.co.capcom.android.jirobiodg`, version code 1000003).
- The game runs at the Vita's native resolution of 960x544. A stable 60 FPS is
  a performance target, not a guarantee.
- Gameplay, menus, movie playback, physical controls, localization, inventory,
  room transitions, autosave restoration and all eleven story entry points
  have been exercised on real Vita hardware. The three boss encounters have
  also been reached in targeted tests; full boss victory and campaign
  completion have not been verified. See
  [hardware parity results](docs/device-parity-20261214.md).
- The APK is read directly; the port can also prepare an extracted data cache
  on the memory card to reduce subsequent loading overhead.

## Setup Instructions (For End Users)

- Enable unsafe homebrew in the HENkaku settings.
- Install [kubridge](https://github.com/bythos14/kubridge/releases) (the original
  port targets v0.3.1_hotfix). Copy `kubridge.skprx` to your taiHEN plugins
  directory and add its path under `*KERNEL` in the active `config.txt`.
  For example:

  ```
  *KERNEL
  ur0:tai/kubridge.skprx
  ```

  Reboot after changing the configuration.
- Make sure `libshacccg.suprx` is installed in `ur0:data/` or
  `ur0:data/external/`. It can be extracted using
  [ShaRKBR33D](https://github.com/Rinnegatamante/ShaRKBR33D).
- Obtain your own legal copy of the Android game as an APK. Create
  `ux0:data/redegeneration/` and copy the APK there (the filename is arbitrary,
  provided it ends in `.apk`).
- Install the release VPK with VitaShell and launch the game from the LiveArea.
  The VPK uses the original port's title ID (`REDG00001`) and bubble name
  (`RE Degeneration`), so installation replaces the existing bubble.
  Back up your game saves before updating.

The loader also searches `ur0:data/redegeneration/`, `ux0:data/` and
`ur0:data/`. A re-signed APK is acceptable if the required internal files are
identical to the supported version:

| File inside APK | SHA-256 |
| --- | --- |
| `lib/armeabi/libjirobiodg.so` | `ce6c9f6f7339f226c1f060744ddb89d7b187d01a8b20571cd417896bf4c4fcf0` |
| `assets/biohazard.s3e` | `3b673d9e88071ad6a83ff892eef394447cf4cb81e540a11ae31f9265a181c271` |

Keep the rest of the original APK contents intact. No separate converted intro
movie is required for the native decoder.

## Controls and Optional Modes

The default control scheme combines physical buttons and the front touchscreen.
The analog sticks and D-pad emulate the game's directional input; Cross and
Circle interact with context-sensitive controls, L/R operate context-sensitive
actions and aiming, Start opens menus, and Square simulates a shake gesture.
The game also supports direct touchscreen input.

Optional files in `ux0:data/redegeneration/` are read at startup:

- `touchicons`: retain the original mobile HUD textures.
- `keypad`: use the reference port's alternative five-key input mode (D-pad,
  left stick and Cross), with the corresponding guest HUD compatibility patches.
- `noextract`: skip optional data-cache preparation.
- `lang_en`, `lang_fr`, `lang_es`, `lang_de`, `lang_it`: override the language
  of the replacement button-prompt atlas.
- `autotap.txt`: replay timed input events for development and testing.
- `startlevel.txt`: original development override for New Game. Contains a
  level name and, optionally, a spawn name (for example `infirmary leonspawn`).
  This bypasses normal story progression; use a separate test save.

An example `autotap.txt`:

```text
3000 tap 480 270 120
4000 btn 0x8 120
5000 stick 128 0 500
6000 key 23 120
```

Times are milliseconds from input initialization. Tap coordinates use the
960x544 screen; stick values range from 0 to 255 (neutral 128); button masks
are Vita controller masks; key codes are Android key codes. Omitted or zero
durations default to 120 ms. Up to 256 events are loaded in file order.
Remove the optional files to restore normal operation on the next launch.
The keypad mode is experimental until its on-device comparison is complete.

## Build Instructions (For Developers)

The current build pipeline targets Windows and requires a
[VitaSDK](https://github.com/vitasdk) toolchain built for the softfp ABI,
along with the following softfp dependencies:

- [vitaGL](https://github.com/Rinnegatamante/vitaGL), with the legacy GLES
  pipeline and softfp support enabled.
- [vitaShaRK](https://github.com/Rinnegatamante/vitaShaRK), libmathneon,
  kubridge and taiHEN import stubs.
- VitaSDK builds of libzip, zlib, bzip2, liblzma, zstd, OpenSSL and pthread.
- Android NDK JNI headers, Python 3, and a working MSYS2 bash/make installation.
- A locally available PSP2 shader compiler (`psp2cgc`) to compile the overlay
  shaders from their source files.

The minimal FFmpeg 6.1.3 decoder is built by the included script from a
SHA-256-pinned upstream source archive. It is not downloaded as a prebuilt
binary.

Set `REDEG_SDK_ROOT` to your verified softfp SDK if it is not installed at one
of the default paths; set `REDEG_JNI_INCLUDE` to the directory containing
`jni.h`, `REDEG_CGC` to the shader compiler, and `REDEG_MSYS_BASH` if needed.
Install the Python dependency `pyelftools` and generate the local import
inventory from your own copy of the game:

```powershell
python tools/inspect_guest.py --apk path/to/your/game.apk
python tools/build_ffmpeg_softfp.py
python tools/build_loader_probe.py
```

The development executable and its adjacent SFO are generated under
`build/loader_probe/`. The SFO has ATTRIBUTE2=12 for devkit execution.
Use `tools/run_probe.ps1 -NoDebugger` for devkit testing.

To package a tested eboot locally with the original LiveArea artwork,
provide your own reference VPK and the SHA-256 of your tested executable:

```powershell
python tools/package_release.py --reference path/to/reference.vpk --expect-eboot-sha256 <tested-eboot-sha256>
```

The script writes `build/release/RE-Degeneration.vpk` and a JSON manifest.
It copies only the reference SFO and LiveArea assets, never the reference
eboot or game data. The artwork is not included in the source repository.
See [release package notes](docs/release-package.md) for the hardware
smoke test and the accompanying local relink materials.

See [docs/loader-progress.md](docs/loader-progress.md) for reverse-engineering
evidence, regression tests and remaining release gates. The reference binary
and proprietary test inputs must remain local.

## License and Distribution

The new project code and documentation are licensed under the
[MIT License](LICENSE). Third-party components retain their respective
licenses and notices; see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

Any binary release must be accompanied by the applicable license notices,
complete corresponding library sources (including modifications and build
configuration), and the objects or other materials needed to relink the
application with modified versions of the LGPL libraries. The linked
dependencies' corresponding sources must be verified before public binary
distribution. The MIT license does not override the
requirements of the linked libraries or grant rights to the LiveArea artwork.

Resident Evil Degeneration is owned by Capcom. This unofficial project is not
affiliated with or endorsed by Capcom.

## Credits

- Capcom for the original game.
- TheFloW for the original Android shared-object loader.
- bythos14 for kubridge.
- David Reid for dr_mp3 and dr_wav.
- The FFmpeg developers and the VitaSDK team.
