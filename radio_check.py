"""Operator-requested on-device verification. No TX, calibration or uploads."""
import fcntl,json,os,signal,socket,sys,time
from pathlib import Path

def cat():
    with socket.create_connection(('::1',9200),2) as s:
        s.settimeout(2)
        s.sendall(b'K41;FA;FB;MD;TS;PC;TQ;')
        data=b''
        while b'TQ0;' not in data and b'TQ1;' not in data:
            part=s.recv(4096)
            assert part
            data+=part
        return data.decode().strip()

def displays():
    procs={}
    for proc in Path('/proc').glob('[0-9]*'):
        try:
            args=(proc/'cmdline').read_bytes().split(b'\0')
            if args[:3]==[b'/usr/sbin/kui',b'ip=127.0.0.1',b'--no-sandbox']:
                procs['HDMI' if b'PAN' in args else 'LCD']=proc
        except OSError:
            pass
    return procs

def apps(p):
    return sorted(set(line.split('/')[-1] for line in (p/'maps').read_text().splitlines()
                      if '/opt/k4-' in line and '.so' in line))

def request(op,**fields):
    connection.sendall(json.dumps(dict(op=op,**fields)).encode()+b'\n')
    reply=json.loads(reader.readline())
    assert not reply.get('error'),reply.get('error')
    assert not reply['armed'] and not reply['tx']
    return reply

def idle():
    assert not Path('/run/k4-ft8-test/live-ptt-owner.json').exists()
    for name in ('/var/local/k4-pat/panel','/var/local/k4-pat/engine/session.lock'):
        if Path(name).is_file():
            with open(name,'rb') as f:
                fcntl.flock(f,fcntl.LOCK_EX|fcntl.LOCK_NB)
    assert not request('poll')['monitoring']

connection=socket.socket(socket.AF_UNIX)
connection.settimeout(6)
connection.connect('/run/k4-wspr/station.sock')
reader=connection.makefile('rb')
before=cat()
print('before',before,flush=True)
assert 'TQ0;' in before and ('TS1;' in before or 'TS0;' in before)
idle()
old=displays()
lcd=old['LCD']
print(old,apps(lcd),flush=True)
time.sleep(1)
assert before==cat() and old==displays()
if sys.argv[1]=='reload':
    assert (lcd/'cmdline').read_bytes().split(b'\0')==[b'/usr/sbin/kui',b'ip=127.0.0.1',b'--no-sandbox',b'']
    idle()
    os.kill(int(lcd.name),signal.SIGTERM)
    for _ in range(60):
        time.sleep(.5)
        new=displays()
        assert new.get('HDMI')==old['HDMI']
        if new.get('LCD') and new['LCD']!=lcd:
            loaded=apps(new['LCD'])
            if {'libk4wspr.so','libk4world.so'}<=set(loaded):
                print(new,loaded,cat(),flush=True)
                break
    else:
        raise RuntimeError('LCD plugin load not confirmed')
elif sys.argv[1]=='power':
    import asyncio
    from types import SimpleNamespace
    sys.path.insert(0,'/opt/k4-wspr')
    from driver import Link,k4
    async def check_power():
        link=Link(SimpleNamespace(root=Path('/var/local/k4-wspr')))
        state=await k4.raw_cat(('FA','PC','TQ','TS'))
        link.dial=int(state['FA'])
        idle()
        assert before==cat() and 'PC'+state['PC']+';' in before
        try:
            await link.set_power(37)
            await asyncio.sleep(.3)
            actual=cat()
            print('37 dBm',actual,flush=True)
            assert 'PC050L;' in actual and 'TQ0;' in actual
        finally:
            await link.restore_power()
            after=cat()
            print('after',after,flush=True)
            assert before==after
    asyncio.run(check_power())
elif sys.argv[1]=='rx':
    cfg=request('poll')['config']
    assert not any(cfg[k] for k in ('hop','lookup','solar','psk','wsprnet'))
    try:
        request('save',config=dict(cfg,band='40'))
        reply=request('monitor')
        deadline=time.monotonic()+265
        previous=None
        start=None
        while time.monotonic()<deadline:
            time.sleep(.6)
            reply=request('poll')
            assert reply['monitoring'],reply['status']
            if previous!=reply['status']:
                previous=reply['status']
                print(previous,reply['serial'],reply['level'],reply['calibration']['state'],cat(),flush=True)
            if reply['status']=='Receiving' and start is None:
                start=reply['slot']
            if start and time.time()>start+124:
                print('RX frames',reply['serial'],'decodes',len(reply['history']),'decoder',reply['net'],flush=True)
                break
    finally:
        print('Stop',request('stop')['status'],flush=True)
        request('save',config=cfg)
        after=cat()
        print('after',after,flush=True)
        assert before==after
