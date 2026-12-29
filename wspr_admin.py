"""One-shot front LCD maintenance. Only use installed code, never code from USB."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import signal
import socket
import stat
import subprocess
import sys
import tempfile
import time

if __name__=='__main__':
    sys.path.insert(0,str(Path(__file__).resolve().parent))
import wspr_update as update

ARCHIVE='K4-WSPR-Install.zip'
UNITS=('k4-world.service','k4-wspr.service')
INVENTORY='opt/k4-wspr/inventory.json'
PLUGINS=['opt/k4-'+n+'/plugins/generic/libk4'+n+'.so' for n in ('wspr','world')]
HF_DATA=['P1239-3 Decile Factors.txt']
FILES=set(['opt/k4-world/'+n for n in HF_DATA+['hfdata.json','propagation.py','libhf.so']]+PLUGINS+['etc/systemd/system/'+n for n in UNITS]+
    ['opt/k4-fn-row/apps.d/40-wspr.app']+
    ['opt/k4-world/'+n for n in 'worldfeeds.py openings.py countries.json worldservice.py'.split()]+
    ['opt/k4-wspr/'+n for n in ('station.py driver.py wspr.py reports.py stream.py night.jpg day.jpg '
     'credentials.py shared_audio.py libfftw3f.so.3 live_tx.py wsprd wspr_update.py wspr_admin.py wspr_usb.py').split()])

def sha(data):
    return hashlib.sha256(data).hexdigest()

def require(ok,message):
    if not ok:raise RuntimeError(message)

def inventory(files,version):
    require(set(files)==FILES,update.INCOMPATIBLE)
    return json.dumps(dict(version=version,files={k:sha(v) for k,v in files.items()}),sort_keys=True).encode()

def installed(root):
    files={}
    for name in FILES|{INVENTORY}:
        p=root/name
        require(p.resolve()==p and p.is_file() and not p.stat().st_mode&0o022 and
                (root!=Path('/') or p.stat().st_uid==0),'Check the installation. A program file is missing or unsafe.')
        files[name]=p.read_bytes()
    meta=files.pop(INVENTORY)
    require(meta==inventory(files,update.VERSION),'Installed files changed. Use the local installer.')
    files[INVENTORY]=meta
    return files

def read_drive():
    import wspr_usb as usb
    try:
        dev,number,token=usb.probe()
        with usb.mounted(dev,number,token) as directory:
            fd=os.open(ARCHIVE,os.O_RDONLY|os.O_NONBLOCK|os.O_NOFOLLOW,dir_fd=directory)
            with os.fdopen(fd,'rb') as f:
                st=os.fstat(fd)
                require(stat.S_ISREG(st.st_mode) and 0<st.st_size<=update.MAX_ZIP,update.BAD)
                data=f.read(update.MAX_ZIP+1)
                require(len(data)==st.st_size,update.BAD)
        return token,data
    except usb.UsbExportError as exc:raise RuntimeError(str(exc)) from exc
    except OSError as exc:raise RuntimeError('Place '+ARCHIVE+' at the top level of the front USB drive.') from exc

def review(old,remove):
    result={'current':update.VERSION}
    stamp=sha(old[INVENTORY])+('remove' if remove else 'upgrade')
    files={}
    if not remove:
        drive,data=read_drive()
        version,files=update.verify(data)
        meta=files.pop(INVENTORY,None)
        require(meta==inventory(files,version),update.INCOMPATIBLE)
        files[INVENTORY]=meta
        result['version']=version
        stamp+=drive+sha(data)
    result['ticket']=sha(stamp.encode())
    return result,files

def receiving():
    with socket.create_connection(('::1',9200),timeout=2) as radio:
        radio.sendall(b'TQ;')
        require(radio.makefile('rb').read(4)==b'TQ0;','Return the K4 to receive and try again.')

def poll(path):
    with socket.socket(socket.AF_UNIX) as s:
        s.settimeout(4)
        s.connect('/run/'+path+'.sock')
        s.sendall(b'{"op":"poll"}\n')
        return json.loads(s.makefile('rb').readline())

def idle():
    s=poll('k4-wspr/station')
    require(not any(s[k] for k in ('monitoring','armed','tx_locked','tx')) and not s['calibration']['running'],
            'Halt TX, stop monitoring and finish calibration in WSPR first.')
    receiving()

def lcd(pid):
    proc=Path('/proc')/str(pid)
    args=(proc/'cmdline').read_bytes().split(bytes(1))
    require(args[:3]==[b'/usr/sbin/kui',b'ip=127.0.0.1',b'--no-sandbox'] and b'PAN' not in args,'Use the front LCD.')
    mappings=(proc/'maps').read_text().splitlines()
    for name in PLUGINS:
        p=Path('/')/name
        require(any(line.endswith(str(p)) and int(line.split()[4])==p.stat().st_ino for line in mappings),
                'Display version changed. Restart the K4.')

def write(p,data):
    if data is None:
        if p.exists():p.unlink()
        return
    with tempfile.NamedTemporaryFile(dir=p.parent,delete=False) as f:
        temp=Path(f.name)
        try:
            f.write(data)
            f.flush()
            os.fchmod(f.fileno(),0o755 if p.name=='wsprd' else 0o644)
            os.fsync(f.fileno())
            os.replace(str(temp),str(p))
        finally:
            if temp.exists():temp.unlink()

def control(*args):
    subprocess.run(['/bin/systemctl',*args],check=True,timeout=30,stdout=subprocess.DEVNULL)

def healthy():
    for _ in range(12):
        try:
            if 'feeds' in poll('k4-world/world') and 'armed' in poll('k4-wspr/station'):return
        except (OSError,ValueError):pass
        time.sleep(.5)
    raise RuntimeError('Services did not start.')

def apply(root,old,new,refresh):
    require(not new or set(new)==set(old),update.INCOMPATIBLE)
    changed=[k for k,v in old.items() if new.get(k)!=v]
    require(shutil.disk_usage(root/'opt').free>2*sum(len(x) for x in new.values())+16000000,'Not enough disk space.')
    idle()
    touched=[]
    try:
        control('stop',*UNITS)
        receiving()
        if not new:control('disable',*UNITS)
        for name in changed:
            require((root/name).read_bytes()==old[name],'Files changed. Reopen Setup.')
            touched.append(name)
            write(root/name,new.get(name))
        for name in changed:
            p=root/name
            require(p.read_bytes()==new[name] if new else not p.exists(),'File verification failed.')
        control('daemon-reload')
        if new:
            control('start',*reversed(UNITS))
            healthy()
        receiving()
        refresh()
    except Exception as exc:
        control('stop',*UNITS)
        for name in reversed(touched):write(root/name,old[name])
        control('daemon-reload')
        if not new:control('enable',*UNITS)
        control('start',*reversed(UNITS))
        raise RuntimeError('Change cancelled. Previous files restored. Check the radio and try again.') from exc

def remove_hf_cache(root):
    folder=root/'var/local/k4-world/hf'
    if folder.resolve()!=folder or not folder.is_dir():return
    for name in HF_DATA+[fmt%i for i in range(1,13) for fmt in ('ionos%02d.bin','COEFF%02dW.txt')]:
        for candidate in (name,name+'.part'):
            path=folder/candidate
            if path.is_file() and not path.is_symlink():path.unlink()
    if not any(folder.iterdir()):folder.rmdir()

def main(args):
    action,pid=args[0],int(args[1])
    require(action in ('scan','check','upgrade','remove'),'Invalid action.')
    lcd(pid)
    root=Path('/')
    old=installed(root)
    result,new=review(old,action in ('check','remove'))
    if action in ('scan','check'):return result
    require(args[2:]==[result['ticket']],'The drive or installation changed. Check again.')
    lcd(pid)
    apply(root,old,new,lambda:os.kill(pid,signal.SIGTERM))
    if action=='remove':remove_hf_cache(root)
    return {'done':True}

if __name__=='__main__':
    try:print(json.dumps(main(sys.argv[1:])))
    except RuntimeError as e:print(json.dumps({'error':str(e)}))
    except Exception:print(json.dumps({'error':'Maintenance failed. Check the radio and installation.'}))
