"""Prepare the user's own intro movie for Vita's AVC decoder, locally only."""
import argparse
import hashlib
import io
from pathlib import Path
import subprocess
import tempfile
import zipfile
from inspect_guest import ROOT, SO_SHA, S3E_SHA, get_apk

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--apk',type=Path,default=ROOT/'Game Files for PSVA.zip')
    p.add_argument('--ffmpeg',default='ffmpeg')
    p.add_argument('--output',type=Path,default=ROOT/'build/loader_probe/intro-rdg-avc.mp4')
    args=p.parse_args()
    with zipfile.ZipFile(io.BytesIO(get_apk(args.apk))) as z:
        for member,digest in [('lib/armeabi/libjirobiodg.so',SO_SHA),('assets/biohazard.s3e',S3E_SHA)]:
            if hashlib.sha256(z.read(member)).hexdigest()!=digest: raise ValueError('Unsupported APK')
        data=z.read('assets/intro.mp4')
    args.output.parent.mkdir(parents=True,exist_ok=True)
    if args.output.exists(): raise FileExistsError(args.output)
    with tempfile.TemporaryDirectory(dir=args.output.parent) as tmp:
        source=Path(tmp)/'original.mp4'; source.write_bytes(data)
        target=Path(tmp)/'avc.mp4'
        subprocess.run([args.ffmpeg,'-hide_banner','-loglevel','error','-i',str(source),'-map','0:v:0','-map','0:a:0','-c:v','libx264','-profile:v','baseline','-level','3.0','-pix_fmt','yuv420p','-preset','medium','-crf','18','-c:a','aac','-b:a','96k','-ac','2','-ar','48000','-movflags','+faststart',str(target)],check=True)
        subprocess.run([args.ffmpeg,'-v','error','-xerror','-i',str(target),'-f','null','-'],check=True)
        target.rename(args.output)
    print('Local converted intro:',args.output,args.output.stat().st_size,'bytes; full decode verified')

if __name__=='__main__':main()
