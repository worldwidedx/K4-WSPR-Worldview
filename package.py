"""Assemble a local development package and test the extracted installer."""
from pathlib import Path
import hashlib
import json
import shutil
import subprocess
import sys
import tempfile
import zipfile
import wspr_admin as admin
import wspr_update as update

root=Path(__file__).resolve().parent
build=root/'build'
ft=root.parent/'K4 Firmware/K4-FT8'
dest=build/'K4-WSPR-WorldView-dev.zip'
with tempfile.TemporaryDirectory() as temp:
    staging=Path(temp)/'K4-WSPR'
    payload=staging/'payload'
    wspr=payload/'opt/k4-wspr'
    wspr.mkdir(parents=True)
    for name in ('station.py','wspr.py','reports.py','driver.py','day.jpg','night.jpg'):
        shutil.copyfile(root/name,wspr/name)
    for path in (build/'transport').glob('*.py'):
        shutil.copyfile(path,wspr/path.name)
    for name in ('wsprd','libfftw3f.so.3'):
        shutil.copyfile(build/name,wspr/name)
    for app in ('wspr','world'):
        lib='libk4'+app+'.so'
        folder=payload/('opt/k4-'+app+'/plugins/generic')
        folder.mkdir(parents=True,exist_ok=True)
        if app=='wspr' and '--world-only' in sys.argv:
            # Keep the radio's verified WSPR binary on a map-only update.
            with zipfile.ZipFile(dest) as prior:
                path=str((folder/lib).relative_to(payload).as_posix())
                binary=prior.read('K4-WSPR/payload/'+path)
                if hashlib.sha256(binary).hexdigest()!=json.loads(prior.read('K4-WSPR/manifest.json'))[path]:
                    raise ValueError('Prior WSPR checksum mismatch')
                (folder/lib).write_bytes(binary)
        else:
            shutil.copyfile(build/lib,folder/lib)
    row=payload/'opt/k4-fn-row/apps.d'
    row.mkdir(parents=True,exist_ok=True)
    shutil.copyfile(root/'40-wspr.app',row/'40-wspr.app')
    unit=payload/'etc/systemd/system'
    unit.mkdir(parents=True)
    shutil.copyfile(root/'k4-wspr.service',unit/'k4-wspr.service')
    shutil.copyfile(root/'k4-world.service',unit/'k4-world.service')
    for name in ('worldservice.py','worldfeeds.py','openings.py','countries.json'):
        shutil.copyfile(root/name,payload/'opt/k4-world'/name)
    # Keep the update compatible with the fixed file inventory on existing K4s.
    service=payload/'opt/k4-world/worldservice.py'
    marker='from clockdata import ZONE_BANDS, ZONE_RULES'
    assert service.read_text().count(marker)==1
    service.write_text(service.read_text().replace(marker,(root/'clockdata.py').read_text()))
    marker='    from hdmi import native_map'
    assert service.read_text().count(marker)==1
    service.write_text((root/'hdmi.py').read_text()+'\n'+service.read_text().replace(marker,''))
    for name in ('wspr_usb.py','wspr_update.py','wspr_admin.py'):
        shutil.copyfile(root/name,wspr/name)
    files={f.relative_to(payload).as_posix():f.read_bytes() for f in payload.rglob('*') if f.is_file()}
    (payload/admin.INVENTORY).write_bytes(admin.inventory(files,update.VERSION))
    manifest={f.relative_to(payload).as_posix():hashlib.sha256(f.read_bytes()).hexdigest()
              for f in payload.rglob('*') if f.is_file()}
    (staging/'manifest.json').write_text(json.dumps(manifest,indent=2))
    for f in ('README.md','install.py'):
        shutil.copyfile(root/f,staging/f)
    shutil.copyfile(ft/'installer/K4-FT8/account.py',staging/'account.py')
    shutil.copyfile(ft/'LICENSES/GPL-3.0-or-later.txt',staging/'GPL-3.0-or-later.txt')
    shutil.copyfile(build/'fftw-copyright',staging/'fftw-copyright')
    # Source for this local development build, excluding logs and operator data.
    source=staging/'source'
    source.mkdir()
    for rel in ('receiver/cty.dat','LICENSES/cty.dat_copyright.txt'):
        shutil.copyfile(root.parent/'K4 Firmware/kui-ft8'/rel,source/Path(rel).name)
    for mask in ('*.py','*.cpp','*.h','*.json','*.app','*.service','land.inc'):
        for f in root.glob(mask):
            if mask=='*.json' and f.name not in ('wspr.json','world.json','countries.json'):
                continue
            shutil.copyfile(f,source/f.name)
    shutil.copyfile(ft/'fnapp.h',source/'fnapp.h')
    decoder=root.parent/'K4-WSJT-X'
    for pattern in ('DecoderEngine.h','lib/lookup3.*','lib/wsprd/*.c','lib/wsprd/*.h'):
        for f in decoder.glob(pattern):
            dst=source/'K4-WSJT-X'/f.relative_to(decoder)
            dst.parent.mkdir(parents=True,exist_ok=True)
            shutil.copyfile(f,dst)
    with zipfile.ZipFile(dest,'w',zipfile.ZIP_DEFLATED) as z:
        for f in sorted(staging.rglob('*')):
            if f.is_file():
                z.write(f,f.relative_to(temp))
    with tempfile.TemporaryDirectory() as check:
        with zipfile.ZipFile(dest) as z:
            assert z.testzip() is None
            z.extractall(check)
        cwd=Path(check)/'K4-WSPR'
        subprocess.run([sys.executable,'-B','install.py','selftest'],cwd=cwd,check=True)
        subprocess.run([sys.executable,'-B','-c','import station;station.validate(station.DEFAULT)'],
                       cwd=cwd/'payload/opt/k4-wspr',check=True)
    checksum=hashlib.sha256(dest.read_bytes()).hexdigest()
    Path(str(dest)+'.sha256').write_text(checksum+'  '+dest.name+'\n')
    print(dest,checksum)
    if '--sign' in sys.argv:
        from cryptography.hazmat.primitives import serialization
        key=serialization.load_pem_private_key((root.parent/'k4-publisher-private/k4-wspr.pem').read_bytes(),None)
        prepared=update.prepare(dest.read_bytes())
        data=prepared+key.sign(update.DOMAIN+prepared).hex().encode()
        version,signed=update.verify(data,current='v0.0.0')
        assert version==update.VERSION and signed[admin.INVENTORY]==(payload/admin.INVENTORY).read_bytes()
        release=build/admin.ARCHIVE
        release.write_bytes(data)
        Path(str(release)+'.sha256').write_text(admin.sha(data)+'  '+release.name+'\n')
        print(release,version,admin.sha(data))
