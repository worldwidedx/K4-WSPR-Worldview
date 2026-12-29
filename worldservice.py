"""Read-only radio observer and independent WorldView cache."""
import sys
if __name__=='__main__' and sys.argv[1:]==['--hdmi']:
    from hdmi import native_map
    native_map()
    sys.exit(0)
import asyncio
import base64
from bisect import bisect_right
from functools import lru_cache
import zlib
from clockdata import ZONE_BANDS, ZONE_RULES
import hashlib
import json
import math
import os
from pathlib import Path
import re
import socket
import sqlite3
import time
from collections import deque
import worldfeeds as f
import openings
import propagation as hf

_names,_offsets=json.loads(zlib.decompress(base64.b64decode(ZONE_RULES)))

@lru_cache(maxsize=8)
def grid_zone(grid):
    if not grid or not f.GRID.fullmatch(grid):return 0
    # Each latitude band stores the 180 square centers, then 24 rows
    # of 4320 subsquare centers. A square center is between subsquares.
    x=(ord(grid[0])-65)*10+int(grid[2])
    y=(ord(grid[1])-65)*10+int(grid[3])
    if len(grid)==6:
        x=180+(ord(grid[5])-65)*4320+x*24+ord(grid[4])-65
    data=zlib.decompress(base64.b64decode(ZONE_BANDS[y]))
    return int.from_bytes(data[2*x:2*x+2],'little')

def station_clock(grid,epoch):
    zone=grid_zone(grid)
    if not zone or not 1577836800<=epoch<4133980800:return '',None
    rules=_offsets[zone]
    index=bisect_right(rules,[epoch,86400])-1
    return _names[zone],rules[index][1]

ROOT=Path('/var/local/k4-world')
SOCKET=Path('/run/k4-world/world.sock')
ALERT_DEFAULTS=dict(alertRx=True,alertTx=True,alertRegional=False,alertF2=False,alertXray=True,
                    alertBands=list(f.DIALS),alertRegions=list(openings.ALERT_REGIONS),alertPairs=3,alertRepeat=2)
MAPS=('WSPR','RX','TX','MUF','Paths','Openings','Aurora','Absorption','Greyline')+hf.MAPS
TRIGGERS=('Opening','Storm','Flare','Improving','Twilight')+hf.EVENTS
PREDICTION_BANDS=hf.BANDS+('Follow','Rotate')
LIVE_ROTATION=tuple(b for b in f.DIALS if b!='6')
def initial_prediction_band(band):
    return band if band in PREDICTION_BANDS else '20'

def map_bands(band):
    # The previous shared rotation skipped 60 m and 6 m. Preserve that cycle on upgrade.
    return dict(hfBand=initial_prediction_band(band),liveBands=list(LIVE_ROTATION),
                hfBands=list(LIVE_ROTATION if band=='Rotate' else hf.BANDS),limitHF=False)

def slideshow(cfg):
    view={'Conditions':'MUF','Solar':'Aurora','Activity':'Openings'}.get(cfg.get('view'),'WSPR')
    return dict(mode='Fixed',maps=[view],seconds=60,band=cfg.get('band','All'),overlay=False,
                skip=True,triggers=list(TRIGGERS),**map_bands(cfg.get('band')))

DEFAULT=dict(hf=hf.DEFAULT,grid='',units='km',view='Conditions',band='All',regional=False,solar=True,dormant=True,idle=0,main='K4',external='K4',externalIdle=0,**ALERT_DEFAULTS,
             mainShow=slideshow(dict(view='Conditions')),externalShow=slideshow(dict(view='Conditions')),
             mainFull=False,externalFull=False,alerts=False,labels=True,remember=True,lines=False,rings=False,borders=True)
DELAYS=dict(sunspots=86400,solar=900,aurora=300,drap=300,xray=300,model=600,sensors=600,regional=300)
SCOPED=('model','sensors','regional')
def validate(c):
    if set(c)!=set(DEFAULT) or any(type(c[k])!=type(v) for k,v in DEFAULT.items()):raise ValueError('Settings')
    hf.validate(c['hf'])
    if any(c[k] not in ('K4','WSPR','WorldView') for k in ('main','external')):raise ValueError('Display')
    for key in ('mainShow','externalShow'):
        s=c[key]
        if set(s)!=set(DEFAULT[key]) or any(type(s[k])!=type(v) for k,v in DEFAULT[key].items()):
            raise ValueError('Map settings not saved. Check Display options and try again.')
        if s['mode'] not in ('Fixed','Rotate','Adaptive') or s['seconds'] not in (15,30,60,120,300,600):
            raise ValueError('Map timing')
        if s['band'] not in ['All','Follow','Rotate']+list(f.DIALS):raise ValueError('Map band')
        if s['hfBand'] not in PREDICTION_BANDS:raise ValueError('Prediction band')
        for name,allowed in (('liveBands',f.DIALS),('hfBands',hf.BANDS)):
            picked=s[name]
            if len(picked)<2 or picked!=[b for b in allowed if b in picked]:
                raise ValueError('Choose at least two different bands in frequency order')
        for name,allowed in [('maps',MAPS),('triggers',TRIGGERS)]:
            if any(x not in allowed for x in s[name]) or len(set(s[name]))!=len(s[name]):
                raise ValueError('Map selection')
        if not s['maps'] or (s['mode']=='Fixed' and len(s['maps'])!=1):raise ValueError('Select a map')
    if not 0<=c['externalIdle']<=120 or (c['main']!='K4' and not c['idle']):raise ValueError('Display delay')
    for key in ('alertBands','alertRegions'):
        if any(v not in ALERT_DEFAULTS[key] for v in c[key]) or len(set(c[key]))!=len(c[key]):
            raise ValueError('Invalid alert selection')
    if c['alertPairs'] not in (2,3,5,10) or c['alertRepeat'] not in (0,1,2,4,8,24):
        raise ValueError('Invalid regional alert rule')
    if c['grid'] and not f.GRID.fullmatch(c['grid']):raise ValueError('Invalid Maidenhead grid')
    if c['units'] not in ('km','mi') or c['view'] not in ('Conditions','WSPR','Solar','Activity'):raise ValueError('View')
    if c['band'] not in ['All','Follow']+list(f.DIALS) or not 0<=c['idle']<=120:raise ValueError('Band or timer')

def cat_band():
    # A query only. Never send a frequency, mode or transmit command.
    with socket.create_connection(('::1',9200),1) as s:
        s.settimeout(1)
        s.sendall(b'FA;')
        reply=b''
        while b';' not in reply and len(reply)<512:
            part=s.recv(256)
            if not part:break
            reply+=part
        m=re.search(rb'FA(\d+);',reply)
        if m:
            hz=int(m[1])
            if 5250000<=hz<=5450000:return '60'
            for b,(lo,hi) in zip(f.DIALS,[(1800,2000),(3500,4000),(7000,7300),(10100,10150),(14000,14350),(18068,18168),(21000,21450),(24890,24990),(28000,29700),(50000,54000)]):
                if lo*1000<=hz<=hi*1000:return b
    return ''

def dumps(v):return json.dumps(v,separators=(',',':'),allow_nan=False)

class RegionalSample:
    """Keep only the part of each quarter-hour used by the map and alerts."""
    LIMIT=2500
    def __init__(self):
        self.prefixes={}
        self.previous={}
        self.dirty=True

    def invalidate(self,start):
        self.prefixes.pop(start,None)
        self.dirty=True

    def interval(self,db,start,updated):
        # Retain the same ordering as a descending scan of spots_time. A tie
        # on the two-minute WSPR timestamp is resolved by the newest rowid.
        cached,complete=self.prefixes.get(start,([],False))
        prefix=[]
        updated[start]=(prefix,False)
        for item in cached:
            prefix.append(item)
            yield item[2]
        if not complete:
            seen={(b,r['tx_sign'],r['rx_sign']) for _,b,r in prefix}
            end,ident=(prefix[-1][2]['epoch'],prefix[-1][0]) if prefix else (start+900,0)
            rows=db.execute('''SELECT rowid,band,row FROM spots
                WHERE epoch>=? AND (epoch,rowid)<(?,?) ORDER BY epoch DESC,rowid DESC''',(start,end,ident))
            for rowid,b,raw in rows:
                r=json.loads(raw)
                key=b,r['tx_sign'],r['rx_sign']
                if key in seen:continue
                seen.add(key)
                prefix.append((rowid,b,r))
                yield r
        updated[start]=(prefix,True)

    def rebuild(self,db):
        # Seek to each occupied interval via the existing time index. Read one
        # report from each in turn, stopping once the sample is full.
        updated={}
        active=deque()
        epoch=db.execute('SELECT max(epoch) FROM spots').fetchone()[0]
        while epoch is not None:
            start=epoch//900*900
            active.append(self.interval(db,start,updated))
            epoch=db.execute('SELECT max(epoch) FROM spots WHERE epoch<?',(start,)).fetchone()[0]
        result=[]
        while active and len(result)<self.LIMIT:
            stream=active.popleft()
            row=next(stream,None)
            if row is not None:
                result.append(row)
                active.append(stream)
        self.prefixes=updated
        self.dirty=False
        return result

class Cache:
    def __init__(self,folder):
        self.db=sqlite3.connect(str(folder/'world.sqlite'))
        self.db.executescript("""
        CREATE TABLE IF NOT EXISTS evidence(id INTEGER PRIMARY KEY,payload BLOB);
        CREATE TABLE IF NOT EXISTS cache(key TEXT PRIMARY KEY,value TEXT);
        CREATE TABLE IF NOT EXISTS spots(epoch INTEGER,band TEXT,row TEXT PRIMARY KEY);
        CREATE INDEX IF NOT EXISTS spots_time ON spots(epoch);
        CREATE TABLE IF NOT EXISTS history(epoch INTEGER,kind TEXT,band TEXT,value REAL,PRIMARY KEY(epoch,kind,band));
        """)
        saved=self.read('settings',{})
        # Remove the separate Maps tab from v0.1.18. Keep both display choices intact.
        saved.pop('manualShow',None)
        saved.pop('manualFull',None)
        if saved.get('view')=='Maps':saved['view']='WSPR'
        # v0.1.5 used the grid slot for DXCluster.
        if saved.get('external')=='DXCluster':saved['external']='WSPR'
        # Before independent displays, an HDMI app suppressed the LCD timer.
        if 'main' not in saved and saved.get('idle') and saved.get('external','K4')=='K4':
            saved['main']='WorldView'
        self.cfg=dict(DEFAULT,**saved)
        self.panels=set()
        self.parked=set()
        self.resume=None
        for key in ('mainShow','externalShow'):
            if key not in saved:self.cfg[key]=slideshow(self.cfg)
            else:
                show=self.cfg[key]
                for name,value in map_bands(show.get('band')).items():show.setdefault(name,value)
        if saved.get('alerts') and 'alertRegional' not in saved:
            self.cfg.update(alertRegional=True,alertF2=True)
        validate(self.cfg)
        self.grid=self.cfg['grid'] or self.read('stationGrid','')
        self.feeds=self.read('feeds',{})
        self.routes=[]
        self.openPaths=[]
        self.refresh_routes()
        self.station=self.read('personal',{})
        self.station['status']='Offline'
        self.version=time.time_ns()%1000000000
        self.failed=set()
        self.last_seen=self.read('seen',int(time.time())-1800)
        self.opened=self.last_seen
        self.radio=''
        self.hf=hf.Runner(self,folder/'hf')
        self.pending=None
        self.alerts=self.read('inbox',{})
        self.sequence=self.read('alertSequence',0)
        self.regional=RegionalSample()
        self.public=[]
        self.trim()
        self.summary()
    def read(self,k,default):
        r=self.db.execute('SELECT value FROM cache WHERE key=?',(k,)).fetchone()
        return json.loads(r[0]) if r else default
    def write(self,k,v):
        self.db.execute('INSERT OR REPLACE INTO cache VALUES(?,?)',(k,dumps(v)))
    def trim(self):
        t=int(time.time())
        before=self.db.total_changes
        with self.db:
            self.db.execute('DELETE FROM spots WHERE epoch<?',(t-86400,))
            self.db.execute('DELETE FROM spots WHERE rowid IN (SELECT rowid FROM spots ORDER BY epoch DESC LIMIT -1 OFFSET 30000)')
            if self.db.total_changes!=before:
                # Both retention limits remove only the oldest rows. Entirely
                # expired intervals disappear on rebuild, one may be partial.
                oldest=self.db.execute('SELECT min(epoch) FROM spots').fetchone()[0]
                self.regional.invalidate(oldest//900*900 if oldest is not None else None)
                # The row limit can split a tied timestamp. Skip only reports
                # that are guaranteed to remain in the database.
                previous=self.regional.previous
                if previous and (oldest is None or min(previous.values())<=oldest):
                    self.regional.previous={}
            self.db.execute('DELETE FROM history WHERE epoch<?',(t-604800,))
    def setgrid(self,g):
        if self.grid==g:return
        self.grid=g
        self.routes=[]
        self.openPaths=[]
        self.alerts={}
        self.write('inbox',{})
        self.db.execute('DELETE FROM evidence')
        for k in SCOPED:self.feeds.pop(k,None)
        with self.db:
            self.db.execute('DELETE FROM spots')
            self.db.execute("DELETE FROM history WHERE kind!='kp'")
            self.write('feeds',self.feeds)
        self.regional=RegionalSample()
        self.summary()
        self.version+=1
    def snapshot_offset(self,t):
        return station_clock(self.grid,t)[1]
    def save(self,c):
        c=dict({'hf':self.cfg['hf'],'dormant':self.cfg['dormant']},**c)
        if 'main' not in c:
            c=dict(c,main='WorldView' if c.get('idle') and c.get('external',self.cfg['external'])=='K4' else 'K4')
        c=dict({k:self.cfg[k] for k in ('external','externalIdle','mainFull','externalFull','mainShow','externalShow')},**c)
        # Older Qt panels added null entries while reading the two navigation buttons.
        for key in ('mainShow','externalShow'):
            if isinstance(c[key],dict):
                c[key]={k:v for k,v in c[key].items() if k not in ('choose','events') or v is not None}
                for name in map_bands(None):c[key].setdefault(name,self.cfg[key][name])
        # Preserve filters if an older panel sends only the original settings.
        if not set(c).intersection(ALERT_DEFAULTS):
            c=dict(c,**{k:self.cfg[k] for k in ALERT_DEFAULTS})
        validate(c)
        regional_changed=self.cfg['regional']!=c['regional']
        self.cfg=c.copy()
        self.setgrid(c['grid'] or self.read('stationGrid',''))
        if regional_changed:self.summary()
        with self.db:self.write('settings',c)
        self.activity_changed()
        self.radio=''
        self.evaluate()
        self.version+=1
    def can_sleep(self):
        c=self.cfg
        return (c['dormant'] and c['main']==c['external']=='K4'
                and not (c['solar'] or c['regional'] or c['alerts']))
    def sleeping(self):
        return not self.panels and self.can_sleep()
    def activity_changed(self):
        if self.resume and not self.sleeping():self.resume.set()
        # A parked display has no timer. Disconnecting prompts an immediate
        # resubscription, including after an app update or service restart.
        if self.parked and not self.can_sleep():
            for writer in self.parked:writer.close()
            self.parked.clear()
    async def wait_active(self):
        while self.sleeping():
            if self.resume is None or self.resume.is_set():self.resume=asyncio.Event()
            await self.resume.wait()
    def panel(self,writer,visible):
        if visible:self.panels.add(writer)
        else:self.panels.discard(writer)
        self.activity_changed()
    def enabled(self,key):
        if key=='regional':return self.cfg['regional'] and bool(self.grid)
        return self.cfg['solar'] and (key!='model' or bool(self.grid))
    def refresh_routes(self):
        self.routes=f.route_weather(self.grid,self.feeds.get('model',{}).get('routes',[]),self.feeds,int(time.time()))
    def record(self,key,result):
        now=int(time.time())
        bucket=now//300*300
        with self.db:
            if key=='regional':
                lines=result.pop('_lines',{})
                rows=[]
                encode=json.JSONEncoder(separators=(',',':'),allow_nan=False).encode
                for r in result.pop('spots'):
                    if now-86400<r['epoch']<=now:
                        band=f.band(r['freq'])
                        if band:rows.append((r['epoch'],band,encode(r)))
                cur=self.db.executemany('INSERT OR IGNORE INTO spots VALUES(?,?,?)',rows)
                if cur.rowcount:
                    for start in {t//900*900 for t,_,_ in rows}:self.regional.invalidate(start)
                counts=dict(self.db.execute('SELECT band,count(*) FROM spots WHERE epoch>=? GROUP BY band',(now-900,)))
                for band in f.DIALS:self.hist(bucket,'spots',band,counts.get(band,0))
            elif key=='model':
                values=[r[-1] for r in result['sectors'] if r and r[-1]]
                if values:self.hist(bucket,'muf','',sum(values)/len(values))
                known,masks=f.coverage_masks(result)
                self.hist(bucket,'known','',known)
                for b,mask in masks.items():self.hist(bucket,'favorable',b,mask)
            elif key=='solar':
                for t,k,a in result['kp']:self.hist(t,'kp','',k)
            self.feeds[key]=dict(result,updated=now)
            if key in ('model','drap','aurora'):self.refresh_routes()
            self.write('feeds',self.feeds)
        if key=='regional':
            self.regional.previous={line:t for line,t in lines.items() if now-86400<t<=now}
        self.failed.discard(key)
        self.trim()
        self.summary()
        self.version+=1
    def hist(self,t,k,b,v):
        self.db.execute('INSERT OR REPLACE INTO history VALUES(?,?,?,?)',(t,k,b,v))
    def summary(self):
        self.trend={}
        now=time.time()
        def recent(kind,band):
            rows=list(self.db.execute('SELECT epoch,value FROM history WHERE epoch>? AND kind=? AND band=? ORDER BY epoch DESC LIMIT 2',(now-3600,kind,band)))
            if len(rows)==2 and now-rows[0][0]<1800 and rows[0][0]-rows[1][0]<=1800:
                return rows
            return []
        known=recent('known','')
        common=int(known[0][1]) & int(known[1][1]) if known else 0
        for b in f.DIALS:
            rows=recent('spots',b)
            if rows:self.trend[b+'spots']=rows[0][1]-rows[1][1]
            if f.bearings(common)<f.MIN_BEARINGS:continue
            rows=recent('favorable',b)
            if [r[0] for r in rows]!=[r[0] for r in known]:continue
            current,prior=(f.bearings(int(v)&common) for _,v in rows)
            self.trend[b+'coverage']=(current-prior)/f.bearings(common)
        if not self.cfg['regional']:
            self.public=[]
            self.regional=RegionalSample()
        elif self.regional.dirty:
            self.public=self.regional.rebuild(self.db)
    def persist_alerts(self):
        with self.db:
            self.write('inbox',self.alerts)
            self.write('alertSequence',self.sequence)
        self.version+=1

    def evaluate(self):
        openings.evaluate(self,int(time.time()))

    async def watch(self):
        while True:
            await self.wait_active()
            self.evaluate()
            await asyncio.sleep(15)

    def history_token(self):
        # Bind confirmation to the inactive records and their read state.
        rows=sorted((r['id'],r['last'],r['unread']) for r in self.alerts.values() if not r['current'])
        return hashlib.sha256(dumps(rows).encode()).hexdigest() if rows else ''

    def clear_history(self,token):
        if not token or token!=self.history_token():
            raise ValueError('History changed. Review it and try again.')
        kept={k:r for k,r in self.alerts.items() if r['current']}
        removed=[(r['id'],) for r in self.alerts.values() if not r['current']]
        try:
            with self.db:
                self.db.executemany('DELETE FROM evidence WHERE id=?',removed)
                self.write('inbox',kept)
                self.write('alertSequence',self.sequence)
        except sqlite3.Error as exc:
            raise ValueError('Could not clear history. No alerts were deleted.') from exc
        self.alerts=kept
        self.version+=1
        return len(removed)

    def snapshot(self,rev):
        state={k:self.station.get(k) for k in ('monitoring','tx','armed','band','status')}
        state['timeZone'],state['utcOffset']=station_clock(self.grid,int(time.time()))
        state.update(rev=self.version,radio=self.radio,since=self.opened,hfEvents=self.hf.events,hfWatts=self.hf.watts,
                     dormant=self.sleeping())
        if rev!=self.version:
            state.update(settings=self.cfg,alertAreas=openings.ALERT_REGIONS,grid=self.grid,call=self.station.get('config',{}).get('call',''),
                         routes=self.routes if self.enabled('model') else [],openPaths=self.openPaths,
                         stationGrid=self.read('stationGrid',''),position=self.read('position',[]),dials=f.DIALS,
                         paths=self.station.get('paths',[]),public=self.public if self.cfg['regional'] else [],
                         feeds={k:({n:x for n,x in v.items() if n!='routes'} if k=='model' else v)
                                for k,v in self.feeds.items() if self.enabled(k)},failed=sorted(self.failed),
                         inbox=sorted(self.alerts.values(),key=lambda v:(v['unread'],v['first'],v['id']),reverse=True),
                         historyToken=self.history_token(),trend=self.trend)
        return state
    def request(self,cmd):
        op=cmd.get('op')
        if op=='hf':
            try:return dict(hf=self.hf.request(cmd))
            except (KeyError,TypeError,ValueError,OverflowError) as ex:
                return dict(hf=dict(token=cmd.get('token'),error=str(ex)[:80]))
        if op=='display':
            main=cmd.get('screen')=='main'
            key='main' if main else 'external'
            result={key:self.cfg[key],'delay':self.cfg['idle' if main else 'externalIdle']}
            if main and result[key]=='WorldView':result['full']=self.cfg['mainFull']
            if result[key]=='WSPR':
                s=self.station
                result.update(grid=s.get('config',{}).get('grid',''),history=s.get('history',[]),
                              status=s.get('status','Offline'),band=s.get('band',''),
                              monitoring=bool(s.get('monitoring')),tx=bool(s.get('tx')))
            return result
        if op=='detail':
            return {'opening':openings.detail(self,int(cmd['id']))}
        if op=='clearHistory':
            removed=self.clear_history(cmd.get('token'))
            return dict(self.snapshot(-1),historyCleared=removed)
        if op=='settings':
            self.save(cmd['settings'])
            self.summary()
            return dict(self.snapshot(-1),settingsSaved=True)
        elif op in ('ack','ackAll'):
            if op=='ackAll':
                # IDs increase monotonically. Keep arrivals after the tap unread.
                through=cmd.get('through')
                if type(through) is not int or through<=0:raise ValueError('Invalid alert cutoff')
                selected=lambda ident:ident<=through
            else:
                # Older displays send every ID. The socket already bounds the
                # request size, and a set keeps the matching pass linear.
                ids=cmd.get('ids')
                if not isinstance(ids,list) or any(type(x) is not int for x in ids):
                    raise ValueError('Invalid alert list')
                selected=set(ids).__contains__
            changed=[r for r in self.alerts.values() if r['unread'] and selected(r['id'])]
            for item in changed:item['unread']=False
            try:
                if changed:self.persist_alerts()
            except sqlite3.Error as exc:
                for item in changed:item['unread']=True
                raise ValueError('Could not save alert changes. Try again.') from exc
        elif op=='open':
            self.opened=self.last_seen
        elif op=='close':
            self.last_seen=int(time.time())
            pos=cmd.get('position',[])
            with self.db:
                self.write('seen',self.last_seen)
                if self.cfg['remember'] and len(pos)==3 and all(isinstance(x,(int,float)) and math.isfinite(x) for x in pos):
                    if pos!=self.read('position',[]):
                        self.write('position',pos)
                        self.version+=1
        elif op!='poll':raise ValueError('Unknown request')
        return self.snapshot(cmd.get('rev'))
    async def client(self,reader,writer):
        try:
            while True:
                raw=await reader.readline() if writer in self.parked else await asyncio.wait_for(reader.readline(),45)
                if not raw:break
                try:
                    cmd=json.loads(raw)
                    op=cmd['op']
                    if op in ('open','close'):self.panel(writer,op=='open')
                    if op=='poll' and isinstance(cmd.get('visible'),bool):self.panel(writer,cmd['visible'])
                    reply=self.request(cmd)
                    if op=='display' and cmd.get('watch') is True and self.can_sleep():
                        reply['parked']=True
                        self.parked.add(writer)
                except (ValueError,KeyError,TypeError) as exc:reply={'error':str(exc)}
                writer.write(dumps(reply).encode()+b'\n')
                await asyncio.wait_for(writer.drain(),5)
        except (ValueError,OSError,asyncio.TimeoutError):pass
        finally:
            self.parked.discard(writer)
            self.panel(writer,False)
            writer.close()
    async def collect(self,key):
        loop=asyncio.get_running_loop()
        if key=='regional':
            # On restart the map is already populated from SQLite. Avoid
            # downloading the same window twice while other feeds start up.
            grid=self.grid
            updated=self.feeds.get(key,{}).get('updated',0)
            while self.enabled(key) and grid==self.grid:
                age=time.time()-updated
                if not 0<=age<DELAYS[key]:break
                await asyncio.sleep(min(5,DELAYS[key]-age))
        while True:
            await self.wait_active()
            grid=self.grid
            if self.enabled(key):
                try:
                    args=(grid,) if key in SCOPED else ()
                    previous=self.regional.previous
                    if key=='regional':args=(grid,previous)
                    result=await loop.run_in_executor(None,hf.sunspots if key=='sunspots' else getattr(f,key),*args)
                    if key=='regional' and previous is not self.regional.previous:continue
                    if self.enabled(key) and (grid==self.grid or not args):self.record(key,result)
                except Exception as exc:
                    print(key,type(exc).__name__,str(exc)[:90],flush=True)
                    self.failed.add(key)
                    self.version+=1
            for _ in range((900 if key=='sunspots' and key in self.failed else DELAYS[key])//5):
                if not self.enabled(key) or (key in SCOPED and grid!=self.grid):break
                await asyncio.sleep(5)
            await asyncio.sleep(3)
    async def monitor(self):
        while True:
            await self.wait_active()
            writer=None
            try:
                reader,writer=await asyncio.open_unix_connection('/run/k4-wspr/station.sock',limit=4000000)
                rev=-1
                while not self.sleeping():
                    writer.write(dumps(dict(op='poll',revision=rev)).encode()+b'\n')
                    await writer.drain()
                    state=json.loads(await asyncio.wait_for(reader.readline(),4))
                    self.station.update(state)
                    if state['revision']!=rev:
                        rev=state['revision']
                        g=state['config']['grid']
                        if self.read('settings',None) is None:
                            self.cfg['idle']=state['config'].get('idle',0)
                            self.cfg['main']='WorldView' if self.cfg['idle'] else 'K4'
                            if state['config'].get('call'):self.cfg['solar']=state['config'].get('solar',False)
                            with self.db:self.write('settings',self.cfg)
                        personal=dict(paths=state['paths'],config=dict(call=state['config']['call'],grid=g))
                        if personal!=self.pending:
                            self.pending=personal
                            with self.db:self.write('personal',personal)
                        if g!=self.read('stationGrid',''):
                            with self.db:self.write('stationGrid',g)
                        if not self.cfg['grid']:self.setgrid(g)
                        self.version+=1
                    await asyncio.sleep(2)
            except (OSError,ValueError,KeyError,asyncio.TimeoutError):
                self.station.update(status='Offline',monitoring=False,tx=False,armed=False)
                await asyncio.sleep(5)
            finally:
                if writer:writer.close()
    async def follow(self):
        while True:
            await self.wait_active()
            if self.cfg['band']=='Follow' or any(self.cfg[k]=='WorldView' and
                    'Follow' in (self.cfg[k+'Show']['band'],self.cfg[k+'Show']['hfBand']) for k in ('main','external')):
                try:self.radio=await asyncio.get_running_loop().run_in_executor(None,cat_band)
                except OSError:self.radio=''
            await asyncio.sleep(5)

async def main():
    ROOT.mkdir(exist_ok=True)
    cache=Cache(ROOT)
    observer=asyncio.create_task(cache.monitor())
    await asyncio.sleep(.5)
    if SOCKET.is_socket():SOCKET.unlink()
    server=await asyncio.start_unix_server(cache.client,str(SOCKET),limit=65536)
    os.chmod(SOCKET,0o600)
    async with server:
        await asyncio.gather(server.serve_forever(),observer,cache.follow(),cache.watch(),
                             cache.hf.maintain(),cache.hf.work(),cache.hf.follow_power(),
                             *(cache.collect(k) for k in DELAYS))

if __name__=='__main__':asyncio.run(main())
