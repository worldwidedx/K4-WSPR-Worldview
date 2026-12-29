"""Local, reversible K4 application install. Requires the shared Fn row."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

here=Path(__file__).resolve().parent
app=Path('opt/k4-wspr')
world=Path('opt/k4-world')
row=Path('opt/k4-fn-row/apps.d')
unit=Path('etc/systemd/system/k4-wspr.service')
data=Path('var/local/k4-wspr')
worlddata=Path('var/local/k4-world')


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def upgrade(root,previous,backup,stage=False):
    """Replace only files matching the prior package. Preserve user data."""
    old=json.loads(previous.read_text())
    files=json.loads((here/'manifest.json').read_text())
    retired=set(old)-set(files)
    tables={'opt/k4-world/'+fmt%i for i in range(1,13) for fmt in ('ionos%02d.bin','COEFF%02dW.txt')}
    if retired-tables-{'opt/k4-fn-row/apps.d/41-world.app'}:raise RuntimeError('Cannot retire unknown files')
    for name in retired:
        dest=root/name
        if dest.resolve()!=dest or digest(dest)!=old[name]:raise RuntimeError('Unexpected file '+name)
        if name not in tables and dest.read_bytes()!=b'/opt/k4-world/plugins/generic/libk4world.so k4world\n':
            raise RuntimeError('Unexpected WorldView registration')
    changed=[]
    for name,sha in files.items():
        dest=root/name
        if Path(name).is_absolute() or '..' in dest.parts or dest.resolve()!=dest:
            raise RuntimeError('Invalid destination')
        if digest(here/'payload'/name)!=sha:raise RuntimeError('Invalid payload '+name)
        if name in old:
            if digest(dest)!=old[name]:raise RuntimeError('Modified file '+name)
            if sha==old[name]:continue
        elif dest.exists():raise RuntimeError('Unexpected file '+name)
        changed.append(name)
    changed.extend(sorted(retired))
    if not stage:
        import socket
        with socket.socket(socket.AF_UNIX) as s:
            s.settimeout(3)
            s.connect('/run/k4-wspr/station.sock')
            s.sendall(b'{"op":"poll"}\n')
            r=json.loads(s.makefile('rb').readline())
            if r['monitoring'] or r['armed'] or r['tx_locked'] or r['tx']:raise RuntimeError('WSPR busy')
    backup.mkdir(mode=0o700)
    (backup/'previous.json').write_text(json.dumps(old))
    (backup/'changed.json').write_text(json.dumps(changed))
    folder=root/worlddata
    if folder.resolve()!=folder:raise RuntimeError('Invalid data directory')
    if not folder.exists():
        folder.mkdir(parents=True,mode=0o700)
        if not stage:shutil.chown(folder,user='k4user',group='k4user')
    if not stage:
        import pwd
        if folder.stat().st_uid!=pwd.getpwnam('k4user').pw_uid or folder.stat().st_mode & 0o077:
            raise RuntimeError('Unexpected WorldView data permissions')
    for name in changed:
        if name in old:
            (backup/name).parent.mkdir(parents=True,exist_ok=True)
            # The v0.2.0 monthly tables are immutable. Retain rollback links
            # during migration without writing another full set to the SSD.
            if name in tables and backup.stat().st_dev==(root/name).stat().st_dev:
                os.link(root/name,backup/name)
            else:shutil.copy2(root/name,backup/name)
    done=[]
    try:
        for name in changed:
            dest=root/name
            if name in retired:
                dest.unlink()
                done.append(name)
                continue
            dest.parent.mkdir(parents=True,exist_ok=True)
            with tempfile.NamedTemporaryFile(dir=dest.parent,delete=False) as f:
                f.write((here/'payload'/name).read_bytes())
            os.chmod(f.name,0o755 if dest.name=='wsprd' else 0o644)
            os.replace(f.name,dest)
            done.append(name)
        if any(digest(root/n)!=h for n,h in files.items()):raise RuntimeError('Verification failed')
    except Exception:
        for name in reversed(done):
            if name in old:shutil.copy2(backup/name,root/name)
            else:(root/name).unlink()
        raise
    print('Verified upgrade',changed)


def manage(root,remove,stage):
    files=json.loads((here/'manifest.json').read_text())
    for name,sha in files.items():
        target=root/name
        if target.resolve()!=target or '..' in target.parts or Path(name).is_absolute():
            raise RuntimeError('Unsafe destination '+name)
        if not remove and digest(here/'payload'/name)!=sha:
            raise RuntimeError('Checksum mismatch '+name)
        if target.exists() and (not remove or digest(target)!=sha):
            raise RuntimeError('Existing or changed file '+name)
    if not stage:
        if os.geteuid()!=0 or not (root/row).is_dir() or not (root/row.parent/'plugins/generic/libk4fnrow.so').exists():
            raise RuntimeError('Requires root and the shared K4 Fn row API v1')
        if not remove and len(list((root/row).glob('*.app')))>6:
            raise RuntimeError('One free Fn app slot required')
        import account
        if not account.lookup_account():
            raise RuntimeError('Shared k4user service account is missing')
    if remove:
        if not stage:
            subprocess.run(['systemctl','disable','--now','k4-world.service','k4-wspr.service'],check=True)
        for name in files:
            if (root/name).exists():
                (root/name).unlink()
        sys.path.insert(0,str(here/'payload'/app))
        import wspr_admin
        wspr_admin.remove_hf_cache(root)
        for group in (app,world):
            for folder in (group/'plugins/generic',group/'plugins',group):
                if (root/folder).exists() and not any((root/folder).iterdir()):
                    (root/folder).rmdir()
    else:
        for folder in (root/data,root/worlddata):
            if folder.resolve()!=folder:
                raise RuntimeError('Unsafe data folder')
            if not folder.exists():
                folder.mkdir(parents=True,mode=0o700)
                if not stage:
                    shutil.chown(folder,user='k4user',group='k4user')
            if not stage and (folder.stat().st_uid!=account.lookup_account().pw_uid or folder.stat().st_mode & 0o077):
                raise RuntimeError('Unexpected data folder permissions')
        for name in files:
            dst=root/name
            dst.parent.mkdir(parents=True,exist_ok=True)
            with dst.open('xb') as f:
                f.write((here/'payload'/name).read_bytes())
            dst.chmod(0o755 if dst.name=='wsprd' else 0o644)
    if not stage:
        subprocess.run(['systemctl','daemon-reload'],check=True)
        if not remove:
            subprocess.run(['systemctl','enable','--now','k4-wspr.service','k4-world.service'],check=True)
        print('Restart the K4 normally for Fn changes to take effect.')


if __name__=='__main__':
    os.umask(0o022)
    action=argparse.ArgumentParser()
    action.add_argument('action',choices=['install','remove','selftest','upgrade'])
    action.add_argument('--previous',type=Path)
    action.add_argument('--backup',type=Path)
    args=action.parse_args()
    mode=args.action
    if mode=='selftest':
        with tempfile.TemporaryDirectory() as t:
            root=Path(t).resolve()
            manage(root,False,True)
            assert (root/app/'wsprd').stat().st_mode & 0o111
            (root/data/'sample').write_text('saved')
            (root/worlddata/'sample').write_text('saved')
            previous=json.loads((here/'manifest.json').read_text())
            legacy=root/row/'41-world.app'
            legacy.write_bytes(b'/opt/k4-world/plugins/generic/libk4world.so k4world\n')
            previous[legacy.relative_to(root).as_posix()]=digest(legacy)
            old=root/app/'station.py'
            old.write_text('previous')
            previous[str(app/'station.py')]=digest(old)
            retired=root/world/'ionos04.bin'
            retired.write_bytes(b'old month')
            previous[retired.relative_to(root).as_posix()]=digest(retired)
            (root/'old.json').write_text(json.dumps(previous))
            upgrade(root,root/'old.json',root/'backup',True)
            assert not legacy.exists() and (root/'backup'/row/legacy.name).exists()
            assert not retired.exists() and (root/'backup'/world/retired.name).read_bytes()==b'old month'
            assert (root/'backup'/app/'station.py').read_text()=='previous'
            cache=root/worlddata/'hf'
            cache.mkdir()
            for name in ('ionos01.bin','COEFF01W.txt','ionos02.bin.part'):(cache/name).write_bytes(b'cached')
            (cache/'keep').write_bytes(b'private')
            manage(root,True,True)
            assert list(cache.iterdir())==[cache/'keep']
            assert (root/data/'sample').read_text()=='saved'
            assert (root/worlddata/'sample').read_text()=='saved'
            assert not (root/unit).exists()
            print('Staged installation and removal passed')
    elif mode=='upgrade':
        if not args.previous or not args.backup:action.error('Provide --previous manifest.json and --backup folder')
        upgrade(Path('/'),args.previous,args.backup)
        subprocess.run(['systemctl','daemon-reload'],check=True)
        subprocess.run(['systemctl','enable','--now','k4-world.service'],check=True)
        print('Restart the idle WSPR service and reload the K4 LCD.')
    else:
        manage(Path('/'),mode=='remove',False)
