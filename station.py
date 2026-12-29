"""Local station controller. No automatic arming on startup or reconnect."""
import asyncio
import collections
import contextlib
import datetime as dt
import json
import math
import os
from pathlib import Path
import random
import re
import signal
import sqlite3
import sys
import tempfile
import time
import wave

from driver import k4, Link, Burst, Waterfall, POWER, Credentials, require
from wspr import DIALS, symbols, RATE
import reports

BASE=Path(__file__).resolve().parent
DEFAULT=dict(call='',grid='',band='20',power=37,hz=1500,pct=20,hop=False,balanced=True,
             bands=['20'],dawn=['20'],dusk=['20'],night=['20'],rxonly=[],
             psk=False,wsprnet=False,lookup=False,solar=False,idle=0,dormant=True)
PREFERRED=['160','80','60','40','30','20','17','15','12','10']


def period(grid,slot):
    # Local solar hour angle. Grayline windows are centered on rise and set.
    if not grid:
        return 'bands'
    lon=20*(ord(grid[0])-65)+2*int(grid[2])-179
    lat=10*(ord(grid[1])-65)+int(grid[3])-89.5
    day=time.gmtime(slot).tm_yday
    dec=.4091*math.sin(2*math.pi*(day-81)/365.24)
    x=-math.tan(math.radians(lat))*math.tan(dec)
    if abs(x)>=1:
        return 'night' if x>0 else 'bands'
    arc=math.degrees(math.acos(x))/15
    hour=(slot/3600+lon/15)%24-12
    if abs(abs(hour)-arc)<=.5:
        return 'dawn' if hour<0 else 'dusk'
    return 'bands' if abs(hour)<arc else 'night'


def wsjtx_table(pct,rng):
    """UTC two-hour plan following WSJT-X WSPR/WsprTxScheduler.cpp."""
    if pct in (0,100):
        return [bool(pct)]*60
    table=[False]*60
    if pct<=25:
        i=0
        while True:
            i+=1+int(100/pct-2+3*rng.randrange(100)/100)
            if i>=60:
                return table
            table[i]=True
    minimum,limit=(1,1) if pct<33 else (2,1) if pct<50 else (3,2) if pct<60 else (4,3)
    for _ in range(101):
        for column in range(10):
            indexes=[j for j in range(column,60,10) if not table[j]]
            for j in rng.sample(indexes,max(0,minimum+len(indexes)-6)):
                table[j]=True
        table[0]=False
        run=0
        for j,on in enumerate(table):
            run=run+1 if on else 0
            if run>limit:
                table[j]=False
                run=0
        if all(sum(table[j::10])>=minimum for j in range(10)):
            break
    for _ in range(round(60*pct/100)-sum(table)):
        gap=next((i+n//2 for n in range(13,2,-2) for i in range(60-n)
                  if not any(table[i:i+n])),None)
        if gap is None:
            if any(table[-2:]):
                break
            gap=59
        table[gap]=True
    return table


class Scheduler:
    def __init__(self,rng=random):
        self.rng=rng
        self.sent=[]
        self.reset()

    def reset(self):
        self.credit=0
        self.threshold=None
        self.table_key=None
        self.fallback=[[],[]]
        self.pool=None

    def completed(self,band):
        if band in self.sent:
            self.sent.remove(band)
        self.sent.append(band)

    def due(self,slot,pct,balanced):
        if not balanced:
            key=(slot//7200,pct)
            if self.table_key!=key:
                self.table=wsjtx_table(pct,self.rng)
                self.table_key=key
            return self.table[(slot//120)%60]
        # Jitter the threshold, not the accumulated duty cycle. Even 1%
        # carries across UTC table boundaries. At 20% gaps are 4–6 slots.
        if self.threshold is None:
            self.threshold=100-self.rng.randint(0,min(pct,100-pct))
        self.credit+=pct
        if self.credit<self.threshold:
            return False
        self.credit-=100
        self.threshold=None
        return True

    def plan(self,cfg,slot,armed,once,ready):
        bands=cfg[period(cfg['grid'],slot)] if cfg['hop'] else [cfg['band']]
        if not bands:
            return None,False
        preferred=PREFERRED[(slot//120)%10]
        allowed=set(bands)-set(cfg['rxonly']) if cfg['hop'] else set(bands)
        balanced=cfg['balanced']
        tx=armed and bool(allowed) and (self.due(slot,cfg['pct'],balanced) or once)
        if tx and balanced:
            eligible=[b for b in bands if b in allowed and ready(b)]
            if eligible:
                unserved=[b for b in eligible if b not in self.sent]
                if unserved:
                    return (preferred if preferred in unserved else self.rng.choice(unserved)),True
                return next(b for b in self.sent if b in eligible),True
            tx=False
        pool=(tuple(bands),tuple(sorted(allowed)))
        if self.pool!=pool or not any(self.fallback):
            self.pool=pool
            self.fallback=[[b for b in bands if (b in allowed)==flag] for flag in (False,True)]
            for queue in self.fallback:
                self.rng.shuffle(queue)
        if preferred in bands:
            band=preferred
            for queue in self.fallback:
                if band in queue:
                    queue.remove(band)
        else:
            band=(self.fallback[int(tx)] or self.fallback[int(not tx)]).pop()
        return band,tx and band in allowed and ready(band)


def validate(c):
    require(c.keys()==DEFAULT.keys() and all(type(c[k]) is type(v) for k,v in DEFAULT.items()),
            'Invalid station options')
    require(c['band'] in DIALS and all(b in DIALS for k in ('bands','night','dawn','dusk','rxonly')
                                       for b in c[k]),'Invalid band')
    if c['hop']:
        require(c['grid'] and any(c[k] for k in ('bands','night','dawn','dusk')),'Set grid and schedule')
    require(c['power'] in POWER and 1400<=c['hz']<=1600 and 0<=c['pct']<=100,'Invalid TX settings')
    require(0<=c['idle']<=1440,'Invalid idle period')
    if c['call'] or c['grid']:
        require(re.fullmatch('[A-R]{2}[0-9]{2}([A-X]{2})?',c['grid']),'Check station grid')
        symbols(c['call'],c['grid'][:4],c['power'])
    else:
        require(not any(c[k] for k in ('psk','wsprnet','lookup')),'Save a station first')


def parse(line,slot,dial,cfg):
    f=line.split()
    if len(f)!=8 or not re.fullmatch('[0-9]{4}',f[0]):
        return
    _,snr,delay,freq,drift,call,grid,power=f
    if not re.fullmatch('[A-Z0-9/]{3,16}',call) or not re.fullmatch('[A-R]{2}[0-9]{2}',grid):
        return
    return dict(epoch=slot,dial=dial,tx_sign=call,tx_loc=grid,rx_sign=cfg['call'],rx_loc=cfg['grid'],
                snr=int(snr),dt=float(delay),freq=round(float(freq)*1e6),drift=int(drift),power=int(power))


def row(s):
    return ['',time.strftime('%H%M',time.gmtime(s['epoch'])),s['snr'],s['dt'],s['freq']/1e6,
            s['drift'],s['tx_sign'],s['tx_loc'],s['power']]


async def background(fn,*args):
    return await asyncio.get_running_loop().run_in_executor(None,fn,*args)


class WsprLogin(Credentials):
    """Use the FT8 password protocol on WSPR's own private socket."""
    def _reply(self,ok,text):
        result=super()._reply(ok,text.replace('FT8/FT4','WSPR'))
        if ok and not result['saved']:
            try:
                result['fallback']=Credentials(self.root,Path('/var/local/k4-ft8')).saved()
            except (ValueError,OSError):
                result['fallback']=False
        return result


class Station:
    def __init__(self,root,data):
        self.root,self.data=root,data
        self.sources=[data,Path('/var/local/k4-ft8')]
        self.login=WsprLogin(root,data)
        self.attempt={}
        self.scheduler=Scheduler()
        self.verified=None
        self.cfg=DEFAULT.copy()
        if (data/'station.json').exists():
            self.cfg.update(json.loads((data/'station.json').read_text()))
            validate(self.cfg)
        self.db=sqlite3.connect(str(data/'spots.sqlite'))
        self.db.execute('CREATE TABLE IF NOT EXISTS spots(epoch INTEGER,record TEXT UNIQUE)')
        self.db.execute('CREATE INDEX IF NOT EXISTS bytime ON spots(epoch)')
        self.history=collections.deque((json.loads(x[0]) for x in self.db.execute(
            'SELECT record FROM spots ORDER BY epoch DESC LIMIT 500')),maxlen=500)
        self.band=self.cfg['band']
        self.status='Stopped'
        self.net={}
        self.weather=[]
        self.muf={}
        self.outbound=[]
        self.busy=False
        self.transmitting=False
        self.burst_hz=None
        self.revision=1
        self.sequence=0
        self.heartbeat=0
        self.monitor=self.owner=self.shared=self.link=self.controller=None
        self.armed=self.once=False
        self.slot=None
        self.jobs=set()
        self.settings_changed=asyncio.Event()
        self.wake_watchdog=asyncio.Event()
        self.queues={dest:asyncio.Queue(maxsize=1000) for dest in ('wsprnet','psk')}
        self.sent_count=dict.fromkeys(self.queues,0)
        self.unverified=set()
        self.water=Waterfall()
        self.levels=[]
        self.serial=0
        self.level=0
        self.gap()

    def remember(self,band,result):
        self.attempt[band]=result

    async def login_changed(self):
        self.status='Remote password updated'

    def calibration(self,selected=None):
        selected=selected or self.band
        band=selected+'m'
        inputs=self.verified if self.monitor and selected==self.band else None
        status='missing'
        source=''
        try:
            for directory in self.sources:
                if k4.calibrated(directory,band) is None:
                    continue
                if inputs and k4.calibrated(directory,band,inputs) is None:
                    status='mismatch'
                    continue
                source='WSPR' if directory==self.data else 'FT8'
                status='measured' if inputs else 'saved'
                break
        except (ValueError,OSError,AttributeError,TypeError):
            status='unavailable'
        running=bool(self.monitor and self.operation=='calibrate' and selected==self.band)
        info=self.attempt.get(band,{})
        readings=self.owner.readings if running and self.owner else info
        return dict(band=selected,state=status,source=source,running=running,alc=readings.get('alc',0),
                    drive=readings.get('drive_db'),text=info.get('text',''))

    async def check_inputs(self):
        band=self.band
        self.verified=None
        try:
            values=await k4.raw_cat(('FA','MD','DT','MG','CP','LI','TE'))
        except (OSError,asyncio.TimeoutError,k4.Fault):
            return  # Allow monitoring, but no TX with unverified audio settings.
        if band==self.band and int(values['FA'])==DIALS[band] and values['MD']=='6' and values['DT']=='0':
            self.verified={k:values[k] for k in ('MG','CP','LI','TE')}
            if self.calibration(band)['state']=='measured':
                self.unverified.discard(band)
            else:
                self.unverified.add(band)

    def gain(self,inputs):
        for directory in self.sources:
            g=k4.calibrated(directory,self.band+'m',inputs)
            if g is not None:
                return g

    def gap(self):
        self.buffer=None
        self.water.clear()

    def receive(self,pcm):
        if self.owner:
            return
        for event in self.water.add(pcm):
            self.levels=event['levels']
            self.serial+=1
            self.level=round(self.water.noise_db)
        if self.buffer is not None:
            self.buffer.extend(pcm)

    def spawn(self,coro):
        task=asyncio.create_task(coro)
        self.jobs.add(task)
        task.add_done_callback(self.jobs.discard)
        return task

    async def decode(self,raw,slot,band,cfg):
        try:
            with tempfile.TemporaryDirectory(dir=str(self.root)) as temp:
                wav=Path(temp)/time.strftime('%y%m%d_%H%M.wav',time.gmtime(slot))
                with wave.open(str(wav),'wb') as f:
                    f.setparams((1,2,RATE,0,'NONE','NONE'))
                    f.writeframes(raw[:240*RATE].ljust(240*RATE,b'\0'))
                proc=await asyncio.create_subprocess_exec(str(BASE/'wsprd'),'-f','%.6f'%(DIALS[band]/1e6),
                         str(wav),cwd=temp,stdout=asyncio.subprocess.PIPE,stderr=asyncio.subprocess.DEVNULL)
                try:
                    output,_=await asyncio.wait_for(proc.communicate(),90)
                finally:
                    if proc.returncode is None:
                        proc.kill()
                        await proc.wait()
                require(proc.returncode==0,'Decoder failed')
            best={}
            for line in output.decode('ascii','replace').splitlines():
                spot=parse(line,slot,DIALS[band],cfg)
                if spot and spot['snr']>best.get(spot['tx_sign'],{}).get('snr',-999):
                    best[spot['tx_sign']]=spot
            for spot in best.values():
                rec=json.dumps(spot)
                if not self.db.execute('INSERT OR IGNORE INTO spots VALUES(?,?)',(slot,rec)).rowcount:
                    continue
                self.history.appendleft(spot)
                self.revision+=1
                for destination,queue in self.queues.items():
                    if cfg[destination]:
                        if queue.full():
                            self.net[destination]='full'
                        else:
                            queue.put_nowait(spot)
            self.db.commit()
        except Exception as exc:
            self.net['decoder']=str(exc) or 'Decoder timeout'

    async def uploads(self,dest):
        queue=self.queues[dest]
        while True:
            s=await queue.get()
            if (not self.cfg[dest] or self.cfg['call']!=s['rx_sign'] or self.cfg['grid']!=s['rx_loc']
                    or time.time()-s['epoch']>900):
                queue.task_done()
                continue
            try:
                result=await background(reports.upload,dest,s,self.sequence)
                self.sent_count[dest]+=1
                self.net[dest]=result+' '+str(self.sent_count[dest])
                if dest=='psk':
                    self.sequence=(self.sequence+1)%2**32
            except Exception as exc:
                if self.net.get(dest)!='retry':
                    print(dest,'upload failed:',type(exc).__name__,str(exc)[:120],flush=True)
                self.net[dest]='retry'
                await asyncio.sleep(5)
                if not queue.full():
                    queue.put_nowait(s)
            finally:
                queue.task_done()
            await asyncio.sleep(.15)

    def can_sleep(self):
        return self.cfg['dormant'] and not (self.cfg['lookup'] or self.monitor or self.armed
                or self.owner or self.transmitting or self.busy)

    async def watchdog_delay(self):
        if not self.can_sleep():
            await asyncio.sleep(.35)
            return
        # Preserve the six-second systemd watchdog. Any radio operation
        # immediately wakes the fast controller heartbeat check.
        self.wake_watchdog.clear()
        try:await asyncio.wait_for(self.wake_watchdog.wait(),2)
        except asyncio.TimeoutError:pass

    async def refresh(self):
        last={}
        while True:
            if self.cfg['dormant'] and not self.cfg['lookup']:
                self.settings_changed.clear()
                await self.settings_changed.wait()
                continue
            args=self.cfg['call'],self.cfg['grid']
            if self.cfg['lookup'] and time.monotonic()>=last.get(args,0):
                try:
                    result=await background(reports.heard,*args)
                    if args==(self.cfg['call'],self.cfg['grid']):
                        self.outbound=result
                        self.revision+=1
                    self.net['lookup']='ok'
                except Exception:
                    self.net['lookup']='offline'
                last[args]=time.monotonic()+120
            await asyncio.sleep(3)

    async def burst(self,op,slot):
        require(not self.owner,'Already busy')
        # Freeze the waveform settings before the first CAT round trip.
        burst=Burst(self,self.link.dial,op,slot)
        self.burst_hz=burst.cfg['hz'] if op!='calibrate' else None
        self.transmitting=True
        try:
            if op!='calibrate':
                require(self.armed and self.link.confirmed>=2,'TX not ready')
                await self.link.set_power(burst.cfg['power'])
                if not self.armed:
                    return False
            self.owner=burst
            burst.task=asyncio.create_task(burst.run())
            await asyncio.shield(burst.task)
            require(not burst.error,burst.error)
            return self.armed
        finally:
            if self.owner:
                await self.owner.stop()
            try:
                await self.link.restore_power()
            finally:
                self.transmitting=False
                self.burst_hz=None

    async def until(self,deadline):
        while time.time()<deadline:
            self.link.radio.check()
            require(abs(time.time()-time.monotonic()-self.anchor)<.5,'Clock changed')
            require(time.monotonic()-self.link.radio.format_time<2,'RX audio stopped')
            require(self.link.last_fa==self.link.dial,'VFO A changed')
            await self.link.radio.command('PING;FA;')
            await asyncio.sleep(min(1,max(0,deadline-time.time())))

    async def operate(self,op,band):
        self.link=Link(self)
        self.anchor=time.time()-time.monotonic()
        try:
            self.status='Connecting to K4'
            await self.link.connect()
            self.band=band
            await self.link.tune(self.band)
            if op=='monitor':
                await self.check_inputs()
            if op in ('calibrate','tune'):
                self.status='TEST calibration' if op=='calibrate' else 'Tune'
                await self.burst(op,0)
                return
            self.slot=(int(time.time()+7)//120+1)*120
            while True:
                self.status='Waiting for UTC period'
                await self.until(self.slot-6)
                band,planned=self.scheduler.plan(self.cfg,self.slot,self.armed,self.once,
                    lambda b:b not in self.unverified and self.calibration(b)['state'] in ('saved','measured'))
                if not band:
                    self.slot+=120
                    continue
                if band!=self.band:
                    await self.link.tune(band)
                    self.band=band
                    await self.check_inputs()
                    self.water=Waterfall()
                    self.levels=[]
                state=await k4.raw_cat(('FA','MD','DT','TQ'))
                require(int(state['FA'])==self.link.dial and state['MD']=='6'
                        and state['DT']==state['TQ']=='0','Check DATA A and receive state')
                if not self.verified:
                    await self.check_inputs()
                if planned and self.armed:
                    await self.check_inputs()
                if planned and self.armed and self.verified and self.gain(self.verified) is not None:
                    self.once=False
                    self.status='Preparing TX'
                    sent=await self.burst('send',self.slot)
                    if sent:
                        self.scheduler.completed(band)
                    self.status='Transmitted WSPR' if sent else 'TX halted'
                else:
                    await self.until(self.slot)
                    self.status='Receiving'
                    self.buffer=bytearray()
                    await self.until(self.slot+113)
                    check=await k4.raw_cat(('FA','MD','DT','TQ'))
                    if check==state and self.buffer and abs(len(self.buffer)/24000-113)<.45:
                        self.spawn(self.decode(bytes(self.buffer),self.slot,self.band,self.cfg.copy()))
                    else:
                        self.status='RX gap, period discarded'
                    self.buffer=None
                self.slot+=120
                require(time.time()<self.slot-6,'Missed UTC period')
        except asyncio.CancelledError:
            self.status='Stopped'
        except Exception as exc:
            self.status=str(exc) or type(exc).__name__
        finally:
            self.armed=self.once=False
            self.verified=None
            self.slot=None
            self.gap()
            try:
                await self.link.close()
            except Exception as exc:
                self.status='Check K4 state: '+str(exc)
            self.link=self.monitor=self.controller=None
            self.band=self.cfg['band']

    async def halt(self,stop):
        self.armed=self.once=False
        if self.busy:
            return
        self.busy=True
        try:
            if self.owner:
                await self.owner.stop()
            if stop and self.monitor:
                task=self.monitor
                if not task.done():
                    task.cancel()
                await asyncio.gather(task,return_exceptions=True)
                self.monitor=None
        finally:
            self.busy=False

    async def command(self,cmd,client):
        op=cmd['op']
        if op=='poll':
            if client is self.controller:
                self.heartbeat=time.monotonic()
            return
        if op in ('stop','halt'):
            await self.halt(op=='stop')
            return
        if op=='tx_setting':
            name=cmd.get('field')
            value=cmd.get('value')
            require(name in ('power','hz') and type(value) is int,'Invalid TX setting')
            require(not self.monitor or client is self.controller,'Check active panel')
            if name=='power':
                require(not self.busy and not self.transmitting and not self.owner and
                        (not self.monitor or self.operation=='monitor'),'Wait for receive to adjust power')
            updated=dict(self.cfg,**{name:value})
            validate(updated)
            k4.write_json(self.data/'station.json',updated)
            self.cfg=updated
            return
        require(not self.busy,'Returning to receive')
        if op=='erase':
            self.erased=time.time()
            self.revision+=1
            return
        if op=='save':
            require(not self.monitor,'Stop before Setup')
            cfg=cmd['config']
            cfg.setdefault('balanced',self.cfg['balanced'])
            cfg.setdefault('dormant',self.cfg['dormant'])
            validate(cfg)
            k4.write_json(self.data/'station.json',cfg)
            if (cfg['call'],cfg['grid'])!=(self.cfg['call'],self.cfg['grid']):
                self.outbound=[]
                self.muf={}
            self.cfg=cfg
            self.settings_changed.set()
            self.wake_watchdog.set()
            self.band=cfg['band']
            self.revision+=1
            self.status='Settings saved'
            return
        if op in ('monitor','calibrate','tune'):
            require(not self.monitor,'Stop the current operation first')
            band=self.cfg['band']
            if op=='calibrate':
                band=cmd.get('band')
                require(isinstance(band,str) and band in DIALS,'Select a valid calibration band')
                self.attempt.pop(band+'m',None)
            require(op!='tune' or self.cfg['call'],'Save station first')
            self.controller=client
            self.operation=op
            self.heartbeat=time.monotonic()
            self.armed=op=='tune'
            self.band=band
            self.monitor=asyncio.create_task(self.operate(op,band))
            self.wake_watchdog.set()
            await asyncio.sleep(0)
            return
        if op in ('arm','next'):
            require(op!='arm' or not self.transmitting,'Wait for receive to enable TX')
            require(self.monitor and self.operation=='monitor' and self.link and self.link.confirmed>=2 and self.cfg['call'],
                    'Save station and start Monitor first')
            require(client is self.controller and not self.owner,'Check active panel')
            require(op!='next' or self.armed,'Enable Tx first')
            if op=='arm':
                await self.check_inputs()
                require(self.controller is client and self.monitor and not self.owner and self.verified
                        and self.gain(self.verified) is not None,'Run TX Audio Calibration for this band')
                self.scheduler.reset()
            self.armed=True
            self.once=op=='next'
            return
        raise ValueError('Unknown action')

    def snapshot(self,revision,preview=None):
        now=time.time()
        result=dict(config=self.cfg,band=self.band,dial=DIALS[self.band],status=self.status,
                    calibration=self.calibration(),dials=DIALS,
                    monitoring=bool(self.monitor),armed=self.armed,once=self.once,
                    operation=self.operation if self.monitor else None,burst_hz=self.burst_hz,
                    tx_locked=self.transmitting or self.busy or bool(self.monitor and self.operation!='monitor'),
                    tx=bool(self.owner and self.owner.ownership.flag['keyed']),serial=self.serial,
                    levels=self.levels,level=self.level,slot=self.slot,net=self.net,
                    weather=self.weather if self.cfg['solar'] else [],revision=self.revision,
                    muf={k:v for k,v in self.muf.items() if k not in ('sites','model')}
                    if self.cfg['solar'] and now-self.muf.get('epoch',0)<3600 else {})
        if isinstance(preview,str) and preview in DIALS:
            result['preview']=self.calibration(preview)
        if revision!=self.revision:
            result['ionosondes']=self.muf.get('sites',[]) if self.cfg['solar'] else []
            result['regional']=self.muf.get('model',{}) if self.cfg['solar'] else {}
            result['history']=[row(s) for s in list(self.history)[:100] if s['epoch']>getattr(self,'erased',0)]
            result['paths']=[s for s in self.history if s['epoch']>=now-86400]
            if self.cfg['lookup']:
                result['paths']+=self.outbound
        return result

    async def client(self,reader,writer):
        try:
            while True:
                raw=await asyncio.wait_for(reader.readline(),5)
                if not raw:
                    break
                cmd=json.loads(raw)
                error=''
                try:
                    await self.command(cmd,writer)
                except Exception as exc:
                    error=str(exc)
                result=self.snapshot(cmd.get('revision'),cmd.get('preview'))
                result['error']=error
                result['reply']=cmd.get('op')
                # Only acknowledge a hidden poll sent after any earlier
                # control commands. Never park an active controller's heartbeat.
                if cmd.get('op')=='poll' and cmd.get('hidden') is True and self.can_sleep():
                    result['parked']=True
                    result['session']=cmd.get('session')
                writer.write(json.dumps(result).encode()+b'\n')
                await asyncio.wait_for(writer.drain(),2)
        except (OSError,ValueError,asyncio.TimeoutError):
            pass
        finally:
            writer.close()
            if self.controller is writer:
                await self.halt(True)

    async def run(self):
        await k4.Ownership(self.root).recover()
        path=self.root/'station.sock'
        if path.is_socket():
            path.unlink()
        server=await asyncio.start_unix_server(self.client,str(path),limit=8192)
        os.chmod(path,0o600)
        stop=asyncio.Event()
        for sig in (signal.SIGTERM,signal.SIGINT):
            asyncio.get_running_loop().add_signal_handler(sig,stop.set)
        self.spawn(self.refresh())
        workers={dest:self.spawn(self.uploads(dest)) for dest in self.queues}
        def login_busy():
            return bool(self.monitor or self.owner or self.busy or (self.root/'live-ptt-owner.json').exists())
        async with server, self.login.serve(login_busy,self.login_changed):
            k4.notify('READY=1')
            while not stop.is_set():
                for dest,worker in workers.items():
                    if worker.done():
                        self.net[dest]='error'
                        print(dest,'worker stopped:',worker.exception(),flush=True)
                        workers[dest]=self.spawn(self.uploads(dest))
                k4.notify('WATCHDOG=1')
                if self.monitor and time.monotonic()-self.heartbeat>2.5:
                    await self.halt(True)
                await self.watchdog_delay()
        await self.halt(True)
        for job in list(self.jobs):
            job.cancel()
        await asyncio.gather(*self.jobs,return_exceptions=True)
        self.db.close()


async def serve(root,data):
    # Python 3.8 on K4 binds asyncio.Queue to the loop at construction.
    await Station(root,data).run()


if __name__=='__main__':
    root=Path('/run/k4-wspr')
    data=Path('/var/local/k4-wspr')
    if '--recover' in sys.argv:
        asyncio.run(k4.Ownership(root).recover())
    elif '--login' in sys.argv:
        import getpass,hashlib
        password=getpass.getpass('K4 remote password: ')
        require(password,'Empty password')
        Credentials(root,data)._update(hashlib.sha384(password.encode()).hexdigest().encode())
    else:
        asyncio.run(serve(root,data))
