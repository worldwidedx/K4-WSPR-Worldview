"""K4 WSPR adapter for a private copy of the K4-FT8 transport."""
import array
import asyncio
import cmath
import math
import operator
import time
from types import SimpleNamespace

import live_tx as k4
from live_tx import require
from stream import Audio, Spectrum
from credentials import Credentials
from wspr import DIALS, symbols, pcm

POWER = {20:'001L',23:'002L',27:'005L',30:'010L',33:'020L',37:'050L',
         40:'100L',43:'020H',47:'050H',50:'100H'}


class Waterfall(Spectrum):
    # A narrow-band display only. Mix 1500 Hz to complex baseband, filter
    # before decimating by eight, then shift up 1/4 cycle per output sample
    # so Spectrum can read a contiguous band centred on bin FFT_SIZE/4.
    WINDOW = 3072
    FFT_SIZE = 8192
    HOP = 750
    LOW_HZ = 3000-8*100
    HIGH_HZ = 3000+8*100
    COLUMNS = 960

    def __init__(self):
        super().__init__()
        self.baseband=[]
        weights=[1-math.cos(math.tau*i/32) for i in range(32)]
        self.taps=[w*cmath.exp(-1j*math.tau*i/8)/sum(weights) for i,w in enumerate(weights)]

    def clear(self):
        self.tail.clear()
        self.baseband.clear()

    def add(self,pcm):
        self.tail.extend(pcm)
        raw=memoryview(self.tail).cast('h')
        n=max(0,(len(raw)-24)//8)
        for offset in range(0,n*8,8):
            self.baseband.append(sum(map(operator.mul,self.taps,raw[offset:offset+32])))
        raw.release()
        del self.tail[:16*n]
        while len(self.baseband)>=self.WINDOW:
            rotation=(1,1j,-1,-1j)
            event=self.row(v*rotation[i%4] for i,v in enumerate(self.baseband[:self.WINDOW]))
            del self.baseband[:self.HOP]
            event.update(min_hz=1400,max_hz=1600)
            yield event


def waveform(cfg):
    tones=symbols(cfg['call'],cfg['grid'][:4],cfg['power'])
    return array.array('h',b''.join(pcm(tones,cfg['hz'])))


class Burst(k4.Operation):
    """Retain the FT8 controller's owner lock, independent CAT and meter checks."""
    def __init__(self,service,dial,op,slot):
        super().__init__(service,None,dict(op=op,dial_hz=dial,mode='WSPR'))
        self.slot=slot
        self.cfg=service.cfg.copy()
        self.readings['audio_frames']=0
        self.error=None

    def emit(self,state,text,**fields):
        self.state=state
        self.service.status=text
        if state=='error':
            self.error=text

    def guard(self):
        self.last_ping=self.service.heartbeat
        super().guard()
        require(self.calibrating or self.service.armed,'TX halted')
        if self.snapshot and not self.calibrating:
            require(self.snapshot['PC']==POWER[self.cfg['power']],'K4 RF power changed')

    async def perform(self):
        require(not self.ownership.path.exists(),'Prior PTT recovery incomplete')
        require(self.band and self.dial==DIALS[self.service.band],'Wrong WSPR band')
        await self.radio.open()
        self.inputs=await self.state_check(None,False)
        self.monitor=asyncio.create_task(self.poll())
        self.guard()
        if self.calibrating:
            self.stage_cal('Confirm K4 TEST mode')
            if self.snapshot['TS']=='0':
                self.ownership.set(restore_test=True)
                await self.radio.command('TS1;TS;')
            await k4.confirm_test('1',query=self.radio.cross)
            self.stage_cal('Confirm TEST key-up')
            await self.key(True)
            gain=await self.measure_test_audio()
            self.stage_cal('Restore receive and TEST')
            await self.ownership.recover(self.radio)
            await self.state_check(None,False)
            k4.save_cal(self.service.data,self.band,self.inputs,gain)
            return 'calibrated','Calibration saved for '+self.band
        require(await k4.clock_synced(),'Synchronize K4 UTC before TX')
        gain=self.service.gain(self.inputs)
        require(gain is not None,'Run TEST calibration on '+self.band)
        audio=k4.BurstAudio(self.root,dict(hz=self.cfg['hz'],mode='WSPR'),None)
        if self.request['op']=='tune':
            audio.wave=array.array('h',(int(16000*k4.math.sin(2*k4.math.pi*self.cfg['hz']*i/12000))
                                        for i in range(36000)))
            self.slot=int(time.time())+1
        else:
            audio.wave=await asyncio.get_running_loop().run_in_executor(None,waveform,self.cfg)
            require(self.slot%120==0,'Invalid WSPR slot')
        start=self.slot+1-self.anchor
        await self.wait(start-.65,False,True)
        require(time.monotonic()<start-.35,'Missed WSPR start')
        require(self.service.gain(self.inputs)==gain,'Calibration changed')
        await self.key(False,self.slot)
        await self.pump(start,audio,gain,self.slot,self.cfg['call'])
        return 'sent','Back in receive'


class Link:
    def __init__(self,service):
        self.service=service
        self.radio=k4.Radio(service.root)
        self.audio=Audio()
        self.original=self.dial=None
        self.power={}
        self.seq=None
        self.confirmed=0
        self.last_fa=None

    def receive(self,payload):
        if payload[0]==0:
            self.last_fa=int(payload[5:-1])
            if self.last_fa!=self.dial:
                self.confirmed=0
            return
        if payload[0]!=1:
            return
        if self.seq is not None and payload[2]!=(self.seq+1)%256:
            self.service.gap()
            self.confirmed=0
        self.seq=payload[2]
        if self.last_fa==self.dial and self.dial:
            self.confirmed+=1
            self.service.receive(self.audio.main_pcm(payload))

    async def connect(self):
        auth=None
        for path in self.service.sources:
            auth=Credentials(self.service.root,path).read()
            if auth:
                break
        require(auth,'Setup > Remote Password: save your Globe password')
        try:
            await self.radio.connect_audio(auth,self.receive)
        except k4.LoginRejected as exc:
            raise k4.Fault('Login rejected. Check Setup > Remote Password') from exc
        self.service.shared=SimpleNamespace(current=self.radio)
        self.original=await k4.raw_cat(('FA','MD','TQ','PC'))
        require(self.original['TQ']=='0','K4 is transmitting')
        if self.original['MD']=='6':
            self.original.update(await k4.raw_cat(('DT',)))

    async def tune(self,band):
        if self.dial:
            await self.restore_power()
        self.dial=DIALS[band]
        self.last_fa=None
        self.confirmed=0
        await k4.tune_ft8(band+'m')
        await self.radio.command('FA;PING;')
        for _ in range(50):
            await asyncio.sleep(.04)
            if self.confirmed>=2:
                return
        raise k4.Fault('No fresh PCM on selected dial')

    async def set_power(self,dbm):
        state=await k4.raw_cat(('FA','PC','TQ','TS'))
        require(int(state['FA'])==self.dial and state['TQ']==state['TS']=='0','Check dial, PTT and TEST')
        target=POWER[dbm]
        if target!=state['PC']:
            self.power[self.dial]=(state['PC'],target)
            now=await k4.raw_cat(('PC','TQ'),'PC'+target+';')
            require(now['PC']==target and now['TQ']=='0','Power readback failed')

    async def restore_power(self):
        if self.dial in self.power:
            old,target=self.power[self.dial]
            state=await k4.raw_cat(('FA','PC','TQ'))
            if int(state['FA'])==self.dial and state['TQ']=='0' and state['PC']==target:
                result=await k4.raw_cat(('PC',),'PC'+old+';')
                require(result['PC']==old,'Check restored power')
            del self.power[self.dial]

    async def close(self):
        try:
            await self.restore_power()
            if self.dial and self.original:
                state=await k4.raw_cat(('FA','MD','TQ'))
                if (state['TQ']=='0' and int(state['FA'])==self.dial and state['MD']=='6'
                        and (await k4.raw_cat(('DT',)))['DT']=='0'):
                    old=self.original
                    await k4.raw_cat(('FA',),'FA'+old['FA']+';')
                    await asyncio.sleep(.15)
                    cmd='MD'+old['MD']+';'
                    if 'DT' in old:
                        cmd+='DT'+old['DT']+';'
                    confirm=await k4.raw_cat(('MD','FA'),cmd)
                    require(confirm['MD']==old['MD'] and int(confirm['FA'])==int(old['FA']),
                            'Check restored mode and frequency')
        finally:
            await self.radio.shutdown()
