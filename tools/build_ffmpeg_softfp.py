"""Build the pinned, minimal LGPL FFmpeg decoder in the project build directory.
No global SDK modifications. Requires MSYS2 bash/make and the selected softfp SDK.
"""
import hashlib
import os
import shlex
import subprocess
import tarfile
import urllib.request
from pathlib import Path
from sdk import softfp_sdk

ROOT = Path(__file__).resolve().parents[1]
VERSION = '6.1.3'
SHA256 = 'bc5f1e4a4d283a6492354684ee1124129c52293bcfc6a9169193539fbece3487'
BUILD = ROOT / 'build/ffmpeg-softfp'
SOURCE = BUILD / f'ffmpeg-{VERSION}'
ARCHIVE = BUILD / f'ffmpeg-{VERSION}.tar.xz'

def main():
    sdk, gcc = softfp_sdk()
    bash = Path(os.environ.get('REDEG_MSYS_BASH', 'C:/msys64/usr/bin/bash.exe'))
    if not bash.is_file():
        raise FileNotFoundError('Set REDEG_MSYS_BASH to an MSYS2 bash executable')
    BUILD.mkdir(parents=True, exist_ok=True)
    if not ARCHIVE.exists():
        with urllib.request.urlopen(f'https://ffmpeg.org/releases/{ARCHIVE.name}', timeout=60) as response:
            data = response.read(32*1024*1024+1)
        if hashlib.sha256(data).hexdigest() != SHA256:
            raise RuntimeError('FFmpeg source archive hash mismatch')
        ARCHIVE.write_bytes(data)
    if hashlib.sha256(ARCHIVE.read_bytes()).hexdigest() != SHA256:
        raise RuntimeError('FFmpeg source archive hash mismatch')
    if not (SOURCE / 'configure').is_file():
        with tarfile.open(ARCHIVE) as archive:
            archive.extractall(BUILD, filter='data')
    def msys(p):
        return subprocess.check_output([str(bash), '-c', '/usr/bin/cygpath -u '+shlex.quote(str(p))], text=True).strip()
    prefix = msys(sdk / 'bin/arm-vita-eabi-')
    cc = msys(gcc)
    options = ['--arch=armv7-a','--cpu=cortex-a9','--target-os=none','--enable-cross-compile',
               '--cross-prefix='+prefix,'--cc='+cc,'--disable-everything',
               '--enable-decoder=mpeg4,aac','--enable-demuxer=mov','--enable-parser=mpeg4video,aac',
               '--enable-protocol=file','--disable-network','--disable-programs','--disable-doc',
               '--disable-avdevice','--disable-avfilter','--disable-swscale','--disable-autodetect',
               '--disable-pthreads','--disable-runtime-cpudetect','--disable-armv5te','--disable-armv6t2',
               '--disable-iconv','--disable-stripping',
               '--extra-cflags=-mfloat-abi=softfp -mfpu=neon -fno-short-enums -O3',
               '--extra-ldflags=-mfloat-abi=softfp']
    script = BUILD / 'build.sh'
    script.write_text('set -eu\nexport PATH=/usr/bin:/bin:$PATH\ncd '+shlex.quote(msys(SOURCE))+'\n'
                      +'if test -f ffbuild/config.mak; then /usr/bin/make clean; fi\n'
                      +'./configure '+shlex.join(options)+' > ../configure.log 2>&1\n'
                      +'/usr/bin/make -j8 > ../make.log 2>&1\n', encoding='ascii', newline='\n')
    subprocess.run([str(bash), msys(script)], check=True)
    print('FFmpeg LGPL decoder built:', SOURCE)

if __name__ == '__main__':
    main()
