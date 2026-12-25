"""Build WSJT-X's default WSPR Fano decoder for the K4 runtime."""
from pathlib import Path
import hashlib
import subprocess as sp
import os
import shutil
import tempfile
import urllib.request

root = Path(__file__).resolve().parent
src = root.parent/'K4-WSJT-X/lib/wsprd'
rt = root.parent/'K4 Firmware/analysis/kui-runtime-cache'
cross = Path('/var/tmp/k4-ft8-sdk/cross/usr')
gcc = cross/'lib/gcc-cross/x86_64-linux-gnu/13'
out = root/'build'
out.mkdir(exist_ok=True)
deb = out/'fftw.deb'
if not deb.exists():
    urllib.request.urlretrieve('https://deb.debian.org/debian/pool/main/f/fftw3/libfftw3-single3_3.3.8-2_amd64.deb',deb)
assert hashlib.sha256(deb.read_bytes()).hexdigest()=='95378937f1f7b283fa25cf5d7349c49d5b0a079f9a8aef6a970b1ee139672613'
with tempfile.TemporaryDirectory() as folder:
    tmp=Path(folder)
    sp.run(['dpkg-deb','-x',deb,tmp],check=True)
    shutil.copyfile(tmp/'usr/lib/x86_64-linux-gnu/libfftw3f.so.3',out/'libfftw3f.so.3')
    shutil.copyfile(tmp/'usr/share/doc/libfftw3-single3/copyright',out/'fftw-copyright')
    # The default CLI uses ndepth=-1. Omit optional Fortran OSD fallback.
    code=(src/'wspr_decoder.c').read_text()
    assert code.count('if( (ndepth >= 0) && not_decoded )')==1
    (tmp/'decoder.c').write_text(code.replace('if( (ndepth >= 0) && not_decoded )','if(0)'))
    units='wsprd wsprd_decode wsprsim_utils wsprd_utils tab fano jelinek nhash ../lookup3'.split()
    # K4 glibc predates the public stat symbol. Use its x86-64 v1 ABI.
    (tmp/'stat.c').write_text('#include <sys/stat.h>\nextern int __xstat(int,const char*,struct stat*);\nint stat(const char*p,struct stat*b){return __xstat(1,p,b);}\n')
    sp.run([cross/'bin/x86_64-linux-gnu-gcc-13','-O3','-I',src,'-no-pie','-nostdlib',tmp/'stat.c',
            cross/'x86_64-linux-gnu/lib/crt1.o',gcc/'crtbeginS.o',tmp/'decoder.c',
            *(src/(u+'.c') for u in units),out/'libfftw3f.so.3','-Wl,-rpath,$ORIGIN',
            '-Wl,--dynamic-linker=/lib/ld-linux-x86-64.so.2',
            f'-L{rt}/lib',f'-L{rt}/usr/lib','-l:libm.so.6','-l:libc.so.6','-lgcc',gcc/'crtendS.o',
            '-o',out/'wsprd'],check=True,env=dict(os.environ,LD_LIBRARY_PATH=str(cross/'lib/aarch64-linux-gnu')))
    wrapper=tmp/'decode'
    wrapper.write_text(f'#!/bin/sh\nexec qemu-x86_64 -L "{rt}" "{rt}/lib/ld-linux-x86-64.so.2" --library-path "{out}:{rt}/lib:{rt}/usr/lib" "{out}/wsprd" "$@"\n')
    wrapper.chmod(0o700)
    sp.run(['python3','-m','unittest','-v','test_wspr'],check=True,env=dict(os.environ,K4_WSPRD=str(wrapper)))
