"""Run in WSL. Build the pinned ITU reference C sources for K4 x86-64."""
import os
import re
import shutil
import subprocess as sp
import tempfile
from pathlib import Path

REV='82017594a1c6cacfaa7e86954c4ae7b3a5825a3d'
ORIGIN='https://github.com/ITU-R-Study-Group-3/ITU-R-HF.git'
root=Path(__file__).resolve().parent
out=root/'build'
itu=out/'itu'
lib=out/'libhf.so'
sdk=Path('/var/tmp/k4-ft8-sdk/cross/usr')
rt=root.parent/'K4 Firmware/analysis/kui-runtime-cache/lib'

def main():
    out.mkdir(exist_ok=True)
    if not itu.exists():
        sp.run(['git','init',str(itu)],check=True)
        sp.run(['git','-C',str(itu),'fetch','--depth=1',ORIGIN,REV],check=True)
        sp.run(['git','-C',str(itu),'checkout','--detach',REV],check=True)
    assert sp.check_output(['git','-C',str(itu),'rev-parse','HEAD']).decode().strip()==REV
    with tempfile.TemporaryDirectory() as temp:
        t=Path(temp)
        for family in ('P533','P372'):
            d=itu/family/'Src'/family
            for f in d.iterdir():
                if f.suffix not in ('.h','.c') or (t/f.name).exists():continue
                if family=='P372' and f.stem not in ('Noise','NoiseMemory','InitializeNoise'):continue
                src=f.read_bytes().replace(b'\r\n',b'\n')
                # Link P372 directly instead of dlopen/dlsym on every path.
                if f.name in ('P533.c','PathMemory.c'):
                    a=src.index(b'hLib = dlopen(')
                    b=src.index(b'#endif',a)
                    src=src[:a]+b'\n'+src[b:]
                    src=re.sub(rb'\bdll(P372Version|P372CompileTime|Noise|AllocateNoiseMemory|FreeNoiseMemory|InitializeNoise)\(',rb'\1(',src)
                if f.name=='InitializePath.c':
                    src=src.replace(b'dllInitializeNoise(',b'InitializeNoise(')

                if f.name=='MedianSkywaveFieldStrengthLong.c':
                    # A long arc can need 14 hops (28 penetration points plus 2
                    # F2 points). Reuse the frequency-independent day of control
                    # points for adjacent band/hour queries in this single worker.
                    src=src.replace(b'#define MAXCP\t28',b'#define MAXCP\t30')
                    src=src.replace(b'#define TdM2\t26',b'#define TdM2\t28').replace(b'#define RdM2\t27',b'#define RdM2\t29')
                    src=src.replace(b'smallerCP = 26;',b'').replace(b'smallerCP = 27;',b'')
                    assert b'MAXCP\t30' in src and b'RdM2\t29' in src
                    src=src.replace(b'struct ControlPt CP[MAXCP][24]; // Temp',b'static struct ControlPt CP[MAXCP][24];')
                    src=src.replace(b'for(j=0; j<24; j++) { // hours',b"""
                    static double saved[7];
                    double key[]={path->L_tx.lat,path->L_tx.lng,path->L_rx.lat,path->L_rx.lng,
                                  path->month+1,path->SSN,path->SorL};
                    if(memcmp(saved,key,sizeof key)){
                    memcpy(saved,key,sizeof key);
                    for(j=0; j<24; j++) { """).replace(b'// Restore the path->hour',b'} // Restore the path->hour')
                    # Only solar zenith is used by FindfL at interior D points.
                    for idx in (b'2*i',b'(2*i)+1'):
                        cp=b'&CP['+idx+b'][j]'
                        call=b'CalculateCPParameters(path, '+cp+b');'
                        src=src.replace(call,b'if(i==0 || i==nL) '+call+b' else SolarParameters('+cp+b',path->month,j);')

                    # The magnetic field at each point is invariant across hours.
                    src=src.replace(b'CalculateCPParameters(path, &CP[',b'cached_cp(path, &CP[')
                    src=src.replace(b'CalculateCPParameters(path, &CP',b'cached_cp(path, &CP')
                    src=src.replace(b'#define MAXCP',b"""
static void cached_cp(struct PathData *p,struct ControlPt *cp){
    if(!p->hour){CalculateCPParameters(p,cp);return;}
    IonosphericParameters(cp,p->foF2,p->M3kF2,p->hour,p->SSN);
    SolarParameters(cp,p->month,p->hour);
    FindfoE(cp,p->month,p->hour,p->SSN);
    memcpy(cp->dip,(cp-p->hour)->dip,sizeof cp->dip);
    memcpy(cp->fH,(cp-p->hour)->fH,sizeof cp->fH);
}
#define MAXCP""")
                    src=b'#include <string.h>\n'+src
                (t/f.name).write_bytes(src)
        sp.run([sdk/'bin/x86_64-linux-gnu-gcc-13','-O3','-fcommon','-fPIC','-shared','-nostdlib','-fno-math-errno',
                '-I',str(t),root/'hfmodel.c',*sorted(t.glob('*.c')),f'-L{rt}','-l:libm.so.6','-l:libc.so.6',
                '-Wl,-z,defs,--allow-shlib-undefined','-o',lib],
               env=dict(os.environ,LD_LIBRARY_PATH=str(sdk/'lib/aarch64-linux-gnu')),check=True)
    print(lib)

if __name__=='__main__':main()
