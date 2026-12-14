# Third-party notices

The MIT license in LICENSE covers the new project code and documentation.
It does not relicense third-party software or game artwork.

The application statically links VitaSDK libraries, including vitaGL and
vitaShaRK (LGPL-3.0-or-later), and the minimal FFmpeg 6.1.3 decoder
(LGPL-2.1-or-later). SceShaccCgExt (GPL-3.0) is also statically linked,
as confirmed by the link map. The combined executable is not offered
under MIT alone; its distribution must comply with the applicable GPL
and LGPL terms, including corresponding source and relinking materials.

Sources and original notices:

- vitaGL: https://github.com/Rinnegatamante/vitaGL
- vitaShaRK: https://github.com/Rinnegatamante/vitaShaRK
- SceShaccCgExt: https://github.com/bythos14/SceShaccCgExt
- FFmpeg: https://ffmpeg.org/releases/ffmpeg-6.1.3.tar.xz
- VitaSDK and package sources: https://github.com/vitasdk
- so_util: Andy Nguyen, MIT; see third_party/so_util/LICENSE.
- dr_libs: David Reid, public domain or MIT No Attribution;
  original notices are in third_party/dr_libs/dr_mp3.h and dr_wav.h.

VitaSDK package dependencies include libzip, zlib, bzip2, liblzma, zstd,
OpenSSL, pthread and math-neon. Their original licenses and notices apply.
The installed toolchain's versions and corresponding sources must be
identified for public binary distribution. The build/relink materials and
dependency provenance report are provided separately from the VPK.

Resident Evil Degeneration and its game artwork belong to their respective
rights holders. The optional local release packaging step imports the
LiveArea artwork from a user-supplied reference VPK; the artwork is not
covered by this project's MIT license. No APK, proprietary game code,
reference eboot or game data is included in the new VPK.
