"""Local WSL cross-build and offscreen K4 panel tests."""
from pathlib import Path
import os
import subprocess as sp
import tempfile
import asyncio

root = Path(__file__).resolve().parent
fw = root.parent/'K4 Firmware'
sdk = Path('/var/tmp/k4-ft8-sdk')
qt = sdk/'5.14.2/gcc_64'
rt = fw/'analysis/kui-runtime-cache'
cross = sdk/'cross/usr'
gcc = cross/'lib/gcc-cross/x86_64-linux-gnu/13'
out = root/'build'
out.mkdir(exist_ok=True)
qemu = ['qemu-x86_64','-L',rt,rt/'lib/ld-linux-x86-64.so.2','--library-path',
        f'{fw}/kui-wsl:{rt}/lib:{rt}/usr/lib:{sdk}/extra-libs']
with tempfile.TemporaryDirectory() as folder:
    tmp = Path(folder)
    cty=fw/'kui-ft8'
    (tmp/'countries.inc').write_bytes(b'static const char countryData[]=R"cty('+
        (cty/'receiver/cty.dat').read_bytes()+b')cty";\n'+
        b'__attribute__((used)) static const char countryNotice[]=R"notice('+
        (cty/'LICENSES/cty.dat_copyright.txt').read_bytes()+b')notice";\n')
    for sub in ('GL','KHR'):
        (tmp/sub).symlink_to('/usr/include/'+sub)
    flags = [f'-I{qt}/include',f'-I{fw}/K4-FT8',f'-I{tmp}',
             *[f'-I{qt}/include/Qt{x}' for x in ('Core','Gui','Widgets','Network')]]
    sp.run([*qemu,qt/'bin/moc',*flags,root/'world.cpp','-o',tmp/'world.moc'],check=True)
    sp.run([*qemu,qt/'bin/moc',*flags,root/'wspr.cpp','-o',tmp/'wspr.moc'],check=True)
    for source, target, opts in [
        ('wspr.cpp',out/'libk4wspr.so',['-shared']),
        ('world.cpp',out/'libk4world.so',['-shared']),
        ('screen.cpp',tmp/'screen',['-no-pie',cross/'x86_64-linux-gnu/lib/crt1.o'])]:
        sp.run([cross/'bin/x86_64-linux-gnu-g++-13','-O2','-Wall','-fPIC','-std=c++14',
                *flags,'-DQT_NO_DEBUG','-nostdlib',*opts,gcc/'crtbeginS.o',root/source,
                f'-L{rt}/usr/lib',f'-L{rt}/lib','-l:libQt5Widgets.so.5','-l:libQt5Gui.so.5',
                '-l:libQt5Network.so.5','-l:libQt5Core.so.5','-l:libstdc++.so.6','-l:libgcc_s.so.1','-l:libm.so.6','-l:libc.so.6',
                gcc/'crtendS.o','-Wl,--allow-shlib-undefined,-z,defs','-o',target],check=True,
               env=dict(os.environ,LD_LIBRARY_PATH=str(cross/'lib/aarch64-linux-gnu')))
    platforms = tmp/'plugins/platforms'
    platforms.mkdir(parents=True)
    formats=tmp/'plugins/imageformats'
    formats.mkdir()
    (formats/'libqjpeg.so').symlink_to(out/'libqjpeg.so')
    (platforms/'libqoffscreen.so').symlink_to(root.parent/'K4-DXCluster/.build/libqoffscreen.so')
    async def screen():
        import sys
        sys.path.insert(0,str(out/'transport'))
        from station import WsprLogin
        async def changed():
            pass
        async with WsprLogin(tmp,tmp/'private').serve(lambda:False,changed):
            process=await asyncio.create_subprocess_exec(*qemu,tmp/'screen',cwd=out,
           env=dict(PATH=os.environ['PATH'],HOME=folder,XDG_RUNTIME_DIR=folder,
                    K4_WSPR_AUTH_SOCKET=str(tmp/'auth.sock'),
                    K4_WSPR_REPORTS=str(tmp/'sample.json'),
                    QT_QPA_PLATFORM='offscreen',QT_PLUGIN_PATH=str(tmp/'plugins'),K4_WSPR_MAPS=str(root),
                    FONTCONFIG_FILE=str(sdk/'lcd-fonts.conf'),EGL_PLATFORM='surfaceless',
                    LIBGL_ALWAYS_SOFTWARE='1',LIBGL_DRIVERS_PATH=str(rt/'usr/lib/dri')))
            try:
                assert await asyncio.wait_for(process.wait(),150)==0
            finally:
                if process.returncode is None:
                    process.kill()
                    await process.wait()
    asyncio.run(screen())
