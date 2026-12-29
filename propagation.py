"""WorldView HF planning. No radio writes. The native library lives in a
separate, idle-priority process. All frontend requests are nonblocking."""
import asyncio
import base64
import calendar
from collections import OrderedDict
from concurrent.futures import ProcessPoolExecutor
from concurrent.futures.process import BrokenProcessPool
import ctypes as ct
from functools import lru_cache
import hashlib
import json
import math
import multiprocessing
import os
from pathlib import Path
import re
import socket
import time
import urllib.request

import worldfeeds as f

MAPS=('Reliability','Signal','Best','Forecast','Compare')
EVENTS=('Surprise','Coverage','Better')
BANDS=('160','80','60','40','30','20','17','15','12','10')
FREQ=(1.84,3.57,5.36,7.1,10.12,14.1,18.1,21.1,24.93,28.2)
MODES={'SSB':(2400,10),'CW':(500,3),'FT8':(2500,-21),'WSPR':(2500,-30)}
NOISE=('City','Residential','Rural','Quiet rural')
TYPES=('Predicted','Confirmed','Unexpected','Window')
DEFAULT=dict(watts=100,mode='SSB',height=35,noise='Residential',sun=0,arc='Short',
             metric='Margin',weather=False,types=[],threshold=75,lead=1)
DATA=Path(__file__).resolve().parent
DECILES='P1239-3 Decile Factors.txt'
ORIGIN='https://raw.githubusercontent.com/ITU-R-Study-Group-3/ITU-R-HF/'

def month_files(month):
    return ('ionos%02d.bin'%month,'COEFF%02dW.txt'%month)

def window(epoch):
    t=time.gmtime(epoch)
    following=t.tm_mon%12+1
    boundary=calendar.timegm((t.tm_year+(following==1),following,1,0,0,0))
    return (t.tm_mon,following),boundary

def valid_file(path,expected):
    if path.is_symlink() or not path.is_file() or path.stat().st_size>12000000:return False
    with path.open('rb') as stream:
        digest=hashlib.sha256()
        for chunk in iter(lambda:stream.read(262144),b''):digest.update(chunk)
    return digest.hexdigest()==expected

def store_table(path,source,expected):
    remaining=12000000 if path.suffix=='.bin' else 300000
    digest=hashlib.sha256()
    temp=path.with_name(path.name+'.part')
    try:
        with temp.open('xb') as output:
            for chunk in iter(lambda:source.read(262144),b''):
                remaining-=len(chunk)
                if remaining<0:raise ValueError('Oversize HF data '+path.name)
                digest.update(chunk)
                output.write(chunk)
            if digest.hexdigest()!=expected:raise ValueError('HF data checksum '+path.name)
            output.flush()
            os.fsync(output.fileno())
        os.replace(temp,path)
    finally:
        if temp.is_file():temp.unlink()

def prepare_folder(folder,months):
    folder.mkdir(mode=0o700,exist_ok=True)
    if folder.is_symlink():raise ValueError('Invalid HF data folder')
    # Restrict removal to the two known file families and our own partial writes.
    keep={n for m in months for n in month_files(m)}|{DECILES}
    for name in [DECILES]+[n for m in range(1,13) for n in month_files(m)]:
        for candidate in (name,name+'.part'):
            if candidate in keep:continue
            path=folder/candidate
            if path.is_file() or path.is_symlink():path.unlink()
    hashes=json.loads((DATA/'hfdata.json').read_text())
    if not valid_file(folder/DECILES,hashes[DECILES]):
        with (DATA/DECILES).open('rb') as source:store_table(folder/DECILES,source,hashes[DECILES])
    return hashes

def load_table(folder,name,hashes):
    url=ORIGIN+hashes['revision']+'/P372/Data/'+name
    with urllib.request.urlopen(url,timeout=30) as response:
        store_table(folder/name,response,hashes[name])

def table_stats(folder,months):
    """Cheap local check. Rehash the files only on change or if a month is missing."""
    stats=[]
    for name in [DECILES]+[n for month in months for n in month_files(month)]:
        try:
            info=(folder/name).lstat()
            stats.append((info.st_ino,info.st_size,info.st_mtime_ns))
        except OSError:stats.append(None)
    return tuple(stats)

def station_busy(station,now,lead=10):
    return (station.get('tx') or station.get('tx_locked') or station.get('calibration',{}).get('running') or
            (station.get('monitoring') and (now%120>=120-lead or now%120<5)))

def validate(p):
    if not isinstance(p,dict) or set(p)!=set(DEFAULT) or any(type(p[k])!=type(v) for k,v in DEFAULT.items()):
        raise ValueError('Propagation settings')
    if (p['watts'] not in (0,5,10,25,50,100,200,500,1000,1500) or p['mode'] not in MODES
        or p['height'] not in (15,20,25,30,35,40,50,60,70,80,100,120,150,200)
        or p['noise'] not in NOISE or not 0<=p['sun']<=311 or p['arc'] not in ('Short','Long','Both')
        or p['metric'] not in ('Margin','SNR','dBm') or p['threshold'] not in (50,60,70,75,80,90)
        or p['lead'] not in (0,1,2,3,6) or any(t not in TYPES for t in p['types'])
        or len(set(p['types']))!=len(p['types'])):raise ValueError('Invalid propagation setting')

def sunspots():
    rows=json.loads(f.get(f.NOAA+'json/solar-cycle/predicted-solar-cycle.json')[0])
    # P.371-9 eq. 2: original atlas R12 uses the version 1 scale.
    data={r['time-tag']:max(1,min(311,round(.6*r['predicted_ssn']))) for r in rows
          if re.fullmatch(r'\d{4}-\d{2}',r['time-tag']) and 0<=r['predicted_ssn']<=520}
    if time.strftime('%Y-%m',time.gmtime()) not in data:raise ValueError('No monthly SSN')
    return dict(epoch=int(time.time()),months=data)

def power():
    with socket.create_connection(('::1',9200),1) as s:
        s.settimeout(1)
        s.sendall(b'K41;PC;')
        raw=b''
        while len(raw)<256:
            part=s.recv(256)
            if not part:break
            raw+=part
            m=re.search(rb'PC(\d{3})([LH]);',raw)
            if m:
                return int(m[1])/(10 if m[2]==b'L' else 1)
    return 0

def init_worker(folder):
    global lib,tables,checksums
    tables=folder
    checksums=json.loads((DATA/'hfdata.json').read_text())
    if hasattr(os,'nice'):os.nice(19)
    lib=ct.CDLL(str(DATA/'libhf.so'))
    lib.setup.argtypes=[ct.c_int]*6+[ct.c_double]*7
    if not valid_file(tables/DECILES,checksums[DECILES]):raise ValueError('HF data checksum')
    if lib.start(os.fsencode(str(tables)+'/')):raise RuntimeError('P.533 data unavailable')

@lru_cache(maxsize=2)
def verify_month(month):
    for name in month_files(month):
        if not valid_file(tables/name,checksums[name]):raise ValueError('HF data checksum')
    return True

def circuit(profile,epoch,band,arc,points):
    grid,mode,watts,height,noise,sun,_=profile
    t=time.gmtime(epoch)
    verify_month(t.tm_mon)
    bw,target=MODES[mode]
    mhz=FREQ[band] if isinstance(band,int) else band
    rc=lib.setup(t.tm_year,t.tm_mon,t.tm_hour,sun,noise,arc,*f.grid_center(grid),watts,height,mhz,bw,target)
    if rc:raise RuntimeError('P.533 setup %d'%rc)
    n=len(points)
    coords=(ct.c_double*(n*2))(*(x for pt in points for x in pt))
    buf=(ct.c_float*(n*7))()
    rc=lib.predict(n,coords,buf)
    if rc:raise RuntimeError('P.533 path %d'%rc)
    rows=[]
    for i in range(0,n*7,7):
        rel,snr,dbm,basic,oper=buf[i:i+5]
        if rel<0:rows.append([]);continue
        rows.append([round(rel,1),round(snr,1),round(dbm,1),
                     round(basic,1) if 0<basic<99.89 else 0,round(oper,1) if 0<oper<99.89 else 0,
                     round(snr-target,1),arc])
    return rows

def arcs(profile):
    return (0,1) if profile[-1]=='Both' else (int(profile[-1]=='Long'),)

def rank(row):
    return (row[0],row[5]) if row else (-1,-999)

def tile(profile,epoch,band,step,start,stop):
    w=360//step
    # Preserve the original band index in the pixels so colors do not change
    # when two displays request different Best band comparisons.
    choices=BANDS if band=='Best' else band if isinstance(band,tuple) else (band,)
    indices=tuple(BANDS.index(b) for b in choices)
    pts=[(90-(i//w+.5)*step,-180+(i%w+.5)*step) for i in range(start,stop)]
    out=bytearray()
    for pt in pts:
        best=[]
        win=0
        for arc in arcs(profile):
            for b in indices:
                row=circuit(profile,epoch,b,arc,[pt])[0]
                if rank(row)>rank(best):best,win=row,b
        if best:
            out.extend((round(best[0]),max(0,min(255,round(best[1])+128)),max(0,min(255,round(best[2])+200)),
                        win+1 if best[5]>=0 else 0))
        else:out.extend((255,0,0,0))
    return bytes(out)

def point(profiles,epoch,coords,arc,offset):
    hours=[]
    for h,profile in enumerate(profiles):
        t=epoch+h*3600
        if profile is None:
            hours.append([[] for _ in BANDS])
            continue
        hours.append([circuit(profile,t,b,arc,[coords])[0] for b in range(len(BANDS))])
    # Lowest 0.1 MHz sample with nonnegative median SNR margin.
    luf=0
    for i in range(16,301):
        row=circuit(profiles[offset],epoch+offset*3600,i/10.,arc,[coords])[0]
        if row and row[5]>=0:
            luf=i/10.
            break
    return dict(hours=hours,luf=luf)

def profile(cache,epoch):
    p=cache.cfg['hf']
    if not cache.grid:raise ValueError('Set your station grid in Setup')
    if time.gmtime(epoch).tm_mon not in cache.hf.ready:raise ValueError('P.533 data unavailable')
    watts=p['watts'] or cache.hf.watts
    if not watts:raise ValueError('Waiting for K4 power')
    solar=cache.feeds.get('sunspots',{})
    months=solar.get('months',{})
    key=time.strftime('%Y-%m',time.gmtime(epoch))
    sun=p['sun'] or months.get(key)
    if not sun:raise ValueError('Awaiting monthly SSN · Enable Solar data or set R12 in Propagation')
    return (cache.grid,p['mode'],watts,p['height'],NOISE.index(p['noise']),sun,p['arc'])

# Reference grid in each land region. These are sample paths, never reports.
TARGETS=('DM14','EM17','FM18','BP51','DO33','EN19','FN25','GP44',
         'EK09','FK68','GG66','BK29','JN48','JO89','JN61','KO20',
         'KM72','MN72','ML88','KO85','OM89','OJ10','PM95','RH93',
         'IL37','JJ16','JI64','KI88','KG43','QF56','RF70','RB21')

def regional(profile,epoch,targets,hours,bands):
    result={}
    for area,loc in targets:
        dest=f.grid_center(loc)
        for b in bands:result[b+'|'+area]=(loc,[[] for _ in range(hours)])
        for a in arcs(profile[0]):
            for h,p in enumerate(profile[:hours]):
                for b in bands:
                    row=circuit(p,epoch+3600*h,BANDS.index(b),a,[dest])[0]
                    data=result[b+'|'+area][1]
                    if rank(row)>rank(data[h]):data[h]=row
    return result

def signals(cache,now):
    """Reconcile modeled area samples with recent reports without creating spots."""
    import openings
    runner=cache.hf
    cfg=cache.cfg
    p=cfg['hf']
    if not runner.regime or runner.regime!=runner.region_key(now):return
    observations={}
    for _,fields,rows in openings.groups(cache,now,include_hf=False):
        if rows and fields['status']=='Active':
            observations.setdefault(fields['band']+'|'+fields['region'],[]).extend(rows)
    events=[]
    summaries={}
    for key,(loc,data) in runner.samples.items():
        b,area=key.split('|')
        if not data or not data[0]:continue
        scores=[x[0] if x else -1 for x in data]
        rows=observations.get(key,[])
        rows=[r for r in rows if now-r['epoch']<900]
        pairs={(r['tx_sign'],r['rx_sign']) for r in rows}
        evidence=len(pairs)>=cfg['alertPairs']
        summaries.setdefault(b,[]).append(scores[0])
        ahead=min(p['lead'],len(scores)-1)
        typ=None
        at=0
        if evidence and scores[0]<25:
            typ='Unexpected'
            events.append(dict(event='Surprise',band=b,area=area))
        elif evidence and scores[0]>=p['threshold']:typ='Confirmed'
        if typ not in p['types']:
            typ=None
            peak=max(scores)
            if ('Window' in p['types'] and peak>=p['threshold'] and scores.index(peak)<=ahead and
                min(scores)<peak-5):
                typ='Window'
                at=scores.index(peak)
            elif 'Predicted' in p['types']:
                at=next((i for i,v in enumerate(scores[:ahead+1]) if v>=p['threshold']),-1)
                if at>=0:typ='Predicted'
        if not typ:continue
        stamp=now//3600*3600+at*3600
        row=data[at]
        stamp_last=max(r['epoch'] for r in rows) if evidence else now//3600*3600
        yield 'HF|'+key,dict(band=b,source='P.533 '+typ,region=area,direction=openings.bearing(cache.grid,loc),
            last=stamp_last,status=typ,reference=loc,rel=row[0],arc=row[-1],forecast=stamp),rows if evidence else []
    means={b:sum(s)/len(s) for b,s in summaries.items()}
    if means and runner.prior:
        winner=max(means,key=means.get)
        former=max(runner.prior,key=runner.prior.get)
        if former!=winner and means[winner]>=50:events.append(dict(event='Better',band=winner))
        for b,v in means.items():
            if v-runner.prior.get(b,v)>=15:events.append(dict(event='Coverage',band=b))
    runner.means=means
    if events!=runner.events:
        runner.events=events
        cache.version+=1

class Runner:
    def __init__(self,cache,folder):
        self.cache=cache
        self.folder=folder
        self.ready=set()
        self.table_stamp=None
        self.watts=0
        self.pending=OrderedDict()
        self.done=OrderedDict()
        self.regime=None
        self.samples={}
        self.means={}
        self.prior={}
        self.events=[]
        self.fail=''
        self.wake=None

    async def rotate(self,months):
        loop=asyncio.get_running_loop()
        self.ready.intersection_update(months)
        if len(self.ready)==2 and self.table_stamp==table_stats(self.folder,months):return
        self.table_stamp=None
        try:
            hashes=await loop.run_in_executor(None,prepare_folder,self.folder,months)
            missing={}
            # Check both months locally before making the first network request.
            for month in months:
                for name in month_files(month):
                    if not await loop.run_in_executor(None,valid_file,self.folder/name,hashes[name]):
                        missing.setdefault(month,[]).append(name)
                if month in missing:self.ready.discard(month)
                else:self.ready.add(month)
            if self.wake:self.wake.set()
            for month,names in missing.items():
                for name in names:
                    while self.cache.sleeping() or station_busy(self.cache.station,int(time.time()),40):
                        await self.cache.wait_active()
                        await asyncio.sleep(5)
                        if window(time.time())[0]!=months:return
                    await loop.run_in_executor(None,load_table,self.folder,name,hashes)
                self.ready.add(month)
                if self.wake:self.wake.set()
            self.table_stamp=table_stats(self.folder,months)
        except Exception as exc:
            # Stop this pass on the first failure, retaining all verified files.
            print('WorldView P.533 tables',str(exc)[:120],flush=True)

    def check_interval(self,months):
        return (12 if months[0] in self.ready else 3)*3600

    async def maintain(self):
        # Healthy caches need only five local stat calls every twelve hours.
        previous=None
        due=0
        while True:
            await self.cache.wait_active()
            months,boundary=window(time.time())
            if boundary!=previous or time.monotonic()>=due:
                previous=boundary
                await self.rotate(months)
                due=time.monotonic()+self.check_interval(months)
            # Recheck the clock after a date correction or suspend.
            await asyncio.sleep(max(1,min(3600,boundary-time.time(),due-time.monotonic())))

    def enqueue(self,key,priority):
        if key in self.done:
            self.done.move_to_end(key)
            return
        deadline=time.monotonic()+ (180 if priority>=4 or key[0]=='regions' else 35)
        if key not in self.pending and len(self.pending)>=96:
            victim=max(self.pending,key=lambda x:self.pending[x][0])
            if priority>=self.pending[victim][0]:return
            del self.pending[victim]
        job=self.pending.setdefault(key,[priority,deadline,bytearray()])
        job[0]=min(job[0],priority)
        job[1]=deadline
        if self.wake:self.wake.set()

    def request(self,cmd):
        now=int(time.time())
        epoch=now//3600*3600
        band=cmd.get('band')
        h=cmd.get('hour',0)
        view=cmd.get('view')
        if view not in MAPS or type(h)!=int or not 0<=h<24:raise ValueError('Invalid forecast')
        if band=='6':raise ValueError('6 m is outside P.533 coverage')
        if band not in BANDS:raise ValueError('Select an HF band')
        t=epoch+h*3600
        p=profile(self.cache,t)
        meta=dict(band=band,epoch=t,ssn=p[5],watts=p[2],mode=p[1],target=MODES[p[1]][1],
                  arc=p[-1],token=cmd.get('token'),view=view)
        last=self.cache.feeds.get('sunspots',{}).get('epoch',0)
        meta['solar']='Manual' if self.cache.cfg['hf']['sun'] else 'Cached' if now-last>2*86400 or not self.cache.cfg['solar'] else 'NOAA'
        if 'lat' in cmd:
            lat,lon=float(cmd['lat']),float(cmd['lon'])
            if not (-90<lat<90 and -180<=lon<=180) or cmd.get('arc') not in ('Short','Long'):
                raise ValueError('Choose a destination away from the poles')
            profiles=[]
            for i in range(24):
                try:profiles.append(profile(self.cache,epoch+i*3600))
                except ValueError:profiles.append(None)
            key=('point',tuple(profiles),epoch,
                 (round(lat,5),round(lon,5)),int(cmd['arc']=='Long'),h)
            self.enqueue(key,0)
            if key in self.done:
                data=self.done[key]
                # The last peak window can end one hour beyond the final column.
                return dict(meta,**data,offsets=[self.cache.snapshot_offset(epoch+i*3600) for i in range(25)])
        else:
            which='Best' if view=='Best' else band
            if view=='Best' and 'bands' in cmd:
                selected=cmd['bands']
                if not isinstance(selected,list) or len(selected)<2 or selected!=[b for b in BANDS if b in selected]:
                    raise ValueError('Choose at least two HF bands')
                if len(selected)<len(BANDS):which=tuple(selected)
            for step in (2,6,10):
                key=('grid',p,t,which,step)
                if key in self.done:
                    self.done.move_to_end(key)
                    meta.update(step=step,digest=self.done[key][0])
                    if meta['digest']!=cmd.get('digest'):meta['pixels']=self.done[key][1]
                    break
            if 'step' not in meta:self.enqueue(('grid',p,t,which,10),1)
            if view=='Forecast':
                # Only manual Play needs a queue of frames for rapid playback.
                for i in range(1,2 if cmd.get('slideshow') else 24):
                    future=epoch+3600*((h+i)%24)
                    try:next_p=profile(self.cache,future)
                    except ValueError:continue
                    self.enqueue(('grid',next_p,future,band,10),3 if i<=2 else 5)
                meta['localOffset']=self.cache.snapshot_offset(t)
            step=meta.get('step',99)
            if step>2:self.enqueue(('grid',p,t,which,6 if step>6 else 2),4 if view=='Forecast' else 2)
            if 'step' in meta:return meta
        busy=self.cache.station
        return dict(meta,waiting=self.fail or ('Paused for WSPR' if busy.get('tx') or busy.get('tx_locked') else 'Calculating P.533…'))

    def region_key(self,now):
        c=self.cache
        p=c.cfg['hf']
        active=c.cfg['alerts'] and p['types']
        adaptive=any(c.cfg[k]=='WorldView' and c.cfg[k+'Show']['mode']=='Adaptive'
            and set(c.cfg[k+'Show']['triggers']).intersection(EVENTS) for k in ('external','main'))
        if not (active or adaptive):return None
        bands=tuple(b for b in c.cfg['alertBands'] if b in BANDS)
        import openings
        labels=tuple((a,g) for a,g in zip(openings.ALERT_REGIONS,TARGETS) if a in c.cfg['alertRegions'] and g!=c.grid[:4])
        if not bands or not labels:return None
        t=now//3600*3600
        hours=24 if 'Window' in p['types'] else p['lead']+1 if 'Predicted' in p['types'] else 1
        try:return ('regions',tuple(profile(c,t+i*3600) for i in range(hours)),t,labels,hours,bands)
        except ValueError:return None

    async def follow_power(self):
        while True:
            await self.cache.wait_active()
            watts=0
            if not self.cache.cfg['hf']['watts']:
                try:watts=await asyncio.get_running_loop().run_in_executor(None,power)
                except OSError:pass
            if self.watts!=watts:
                self.watts=watts
                self.cache.version+=1
            await asyncio.sleep(5)

    async def work(self):
        loop=asyncio.get_running_loop()
        self.wake=asyncio.Event()
        pool=None
        while True:
            # Finish the current bounded batch, then discard unrequested work.
            # Map clients request the current hour and location again on wake.
            if self.cache.sleeping():
                self.pending.clear()
                await self.cache.wait_active()
            now=int(time.time())
            rk=self.region_key(now)
            if rk!=self.regime:
                if rk:self.enqueue(rk,3)
                if self.events:self.events=[];self.cache.version+=1
            for key in list(self.pending):
                if key[2]<now//3600*3600 or self.pending[key][1]<time.monotonic():del self.pending[key]
            if not self.pending:
                self.wake.clear()
                try:await asyncio.wait_for(self.wake.wait(),10)
                except asyncio.TimeoutError:pass
                continue
            if station_busy(self.cache.station,now):
                await asyncio.sleep(.5)
                continue
            key=min(self.pending,key=lambda k:self.pending[k][0])
            job=self.pending[key]
            try:
                if pool is None:
                    pool=ProcessPoolExecutor(max_workers=1,mp_context=multiprocessing.get_context('spawn'),
                                             initializer=init_worker,initargs=(self.folder,))
                if key[0]=='point':
                    result=await loop.run_in_executor(pool,point,*key[1:])
                elif key[0]=='regions':
                    if key!=rk:
                        del self.pending[key]
                        continue
                    if len(job)==3:job.append({})
                    # Bound the time before a tap or a new TX state can interrupt
                    # a scan. Keep adjacent hours on the same side of a month
                    # boundary together to avoid repeatedly loading the atlas.
                    _,profiles,t,labels,hours,bands=key
                    offset=len(job[3])//len(bands)
                    batch=labels[offset:offset+1]
                    part=await loop.run_in_executor(pool,regional,profiles,t,batch,hours,bands)
                    job[3].update(part)
                    if len(job[3])<len(labels)*len(bands):
                        await asyncio.sleep(.025)
                        continue
                    result=job[3]
                    if key==self.region_key(int(time.time())):
                        self.prior=self.means if self.regime and self.regime[2]+3600==key[2] and self.regime[1][0]==key[1][0] and self.regime[3:]==key[3:] else {}
                        self.regime=key
                        self.samples=result
                        self.cache.evaluate()
                    del self.pending[key]
                    continue
                else:
                    total=64800//key[4]**2
                    start=len(job[2])//4
                    count=40 if key[3]=='Best' or isinstance(key[3],tuple) else 128
                    job[2].extend(await loop.run_in_executor(pool,tile,*key[1:],start,min(total,start+count)))
                    if len(job[2])<4*total:
                        self.pending.move_to_end(key)
                        await asyncio.sleep(.012)
                        continue
                    result=(hashlib.sha256(job[2]).hexdigest()[:20],base64.b64encode(job[2]).decode())
                self.done[key]=result
                if len(self.done)>112:self.done.popitem(last=False)
                self.fail=''
                del self.pending[key]
            except Exception as exc:
                print('WorldView P.533',type(exc).__name__,str(exc)[:120],flush=True)
                self.fail='P.533 unavailable · retrying'
                self.pending.pop(key,None)
                if isinstance(exc,BrokenProcessPool):
                    pool.shutdown(wait=False)
                    pool=None
                await asyncio.sleep(10)
