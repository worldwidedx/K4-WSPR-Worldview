import asyncio
import json
import os
import random
import math
import array
from pathlib import Path
import struct
import sys
import tempfile
import time
import unittest
from types import SimpleNamespace
from unittest.mock import patch,AsyncMock

base=Path(__file__).resolve().parent
sys.path.insert(0,str(base/'build/transport'))
import station
from driver import k4, Burst, Link, Waterfall
from reports import packet
sys.path.append(str(base.parent/'K4 Firmware/K4-FT8/receiver'))
from verify_live_tx import K4


class StationTest(unittest.IsolatedAsyncioTestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        root=Path(self.tmp.name)
        self.s=station.Station(root,root)
        self.addCleanup(self.s.db.close)
        self.s.cfg.update(call='K1ABC',grid='FN42')
        self.s.sources=[root]
        self.k=K4()
        self.k.values.update(FA='00014095600',PC='050L')
        self.s.shared=SimpleNamespace(current=self.k.remote(root))
        self.s.link=SimpleNamespace(dial=14095600,confirmed=4)
        k4.save_cal(root,'20m',k4.context(self.k.values,14095600,False,False),.02)

    def test_muf_layer(self):
        def contour(x,value):
            return dict(geometry=dict(type='LineString',coordinates=[[x,-1],[x,1]]),
                        properties={'level-value':value})
        lines=[contour(178,7),contour(-178,14)]
        self.assertEqual(station.reports.contour_value(lines,0,180),10.5)
        with self.assertRaises(ValueError):
            station.reports.contour_value(lines,0,0)
        now=int(time.time())
        def sample(code,lon,age,mhz):
            return dict(station=dict(code=code,longitude=lon,latitude=42,name=code),
                        time=time.strftime('%Y-%m-%dT%H:%M:%SZ',time.gmtime(now-age)),mufd=mhz)
        data=[sample('ABC',289,30,17),sample('ABC',289,100,12),sample('DEF',20,90,23),
              sample('OLD',30,3601,14),sample('BAD',10,50,None),sample('NEW',30,-10,12)]
        self.s.muf=station.reports.nearest_muf(data,'FN42',now)
        self.s.muf['model']=dict(mufd=14,fof2=4,epoch=now)
        self.s.cfg['solar']=True
        state=self.s.snapshot(-1)
        self.assertEqual(state['muf']['mhz'],17)
        self.assertNotIn('sites',state['muf'])
        self.assertEqual(state['regional']['mufd'],14)
        self.assertNotIn('model',state['muf'])
        self.assertEqual([s['lon'] for s in state['ionosondes']],[-71,20])
        self.assertNotIn('ionosondes',self.s.snapshot(state['revision']))
        self.s.cfg['solar']=False
        self.assertEqual(self.s.snapshot(-1)['ionosondes'],[])

    async def test_tx_controls(self):
        s=self.s
        client=object()
        s.monitor=True
        s.controller=client
        s.operation='monitor'
        async def adjust(field,value):
            await s.command(dict(op='tx_setting',field=field,value=value),client)
        for hz in (1400,1501,1600):
            await adjust('hz',hz)
            self.assertEqual(s.cfg['hz'],hz)
        await adjust('power',27)
        self.assertEqual(json.loads((s.data/'station.json').read_text())['power'],27)
        for field,value in [('power',60),('hz',1399),('hz',1601),('band',40)]:
            with self.assertRaises(Exception):
                await adjust(field,value)
        s.transmitting=True
        with self.assertRaises(k4.Fault):
            await adjust('power',50)
        self.assertEqual((s.cfg['power'],s.cfg['hz']),(27,1600))
        self.assertFalse(s.armed)
        self.assertEqual(self.k.commands,[])

    async def test_change_next_frequency_while_sending(self):
        s=self.s
        s.monitor=True
        s.operation='monitor'
        s.armed=True
        client=s.controller=object()
        async def select(hz):
            await s.command(dict(op='tx_setting',field='hz',value=hz),client)
        async def prepare(power):
            await select(1425)
            self.assertEqual(s.snapshot(None)['burst_hz'],1500)
        s.link.set_power=prepare
        s.link.restore_power=AsyncMock()
        async def transmit(burst):
            try:
                self.assertEqual(burst.cfg['hz'],1500)
                await select(1570)
                self.assertEqual(burst.cfg['hz'],1500)
                with self.assertRaises(k4.Fault):
                    await s.command(dict(op='tx_setting',field='power',value=20),client)
            finally:
                s.owner=None
        with patch.object(Burst,'run',transmit):
            await s.burst('send',0)
        self.assertIsNone(s.snapshot(None)['burst_hz'])
        self.assertEqual(Burst(s,s.link.dial,'send',120).cfg['hz'],1570)
        self.assertEqual(json.loads((s.data/'station.json').read_text())['hz'],1570)
        await s.command(dict(op='halt'),client)
        self.assertTrue(s.monitor)
        self.assertFalse(s.armed)
        self.assertFalse(s.once)

    async def test_beacon_power_readback_and_restore(self):
        s=self.s
        s.armed=True
        s.link=Link(s)
        s.link.dial=14095600
        s.link.confirmed=2
        self.k.values['PC']='080H'
        seen=[]
        reject=False
        async def cat(keys,prefix=''):
            if prefix:
                seen.append(prefix)
                if not reject:self.k.values['PC']=prefix[2:-1]
            return await self.k.cat(keys)
        async def on_air(burst):
            try:
                self.assertEqual(burst.cfg['power'],37)
                self.assertEqual(self.k.values['PC'],'050L')
                seen.append('beacon')
            finally:
                s.owner=None
        with patch.object(k4,'raw_cat',cat),patch.object(Burst,'run',on_air):
            await s.burst('send',0)
            self.assertEqual(seen,['PC050L;','beacon','PC080H;'])
            self.assertEqual(self.k.values['PC'],'080H')
            seen.clear()
            reject=True
            with self.assertRaisesRegex(k4.Fault,'Power readback failed'):
                await s.burst('send',120)
            self.assertEqual(seen,['PC050L;'])
            self.assertIsNone(s.owner)

    def test_fields(self):
        c=self.s.cfg
        station.validate(c)
        self.assertEqual(k4.cat_field('PC050L'),('PC','050L'))
        for val in (dict(hz=500),dict(power=60),dict(grid='XX11'),dict(pct=125),
                    dict(hop=True,bands=[],night=[],dawn=[],dusk=[])):
            with self.assertRaises(Exception):
                station.validate(dict(c,**val))
        def choose(bands):
            return self.s.scheduler.plan(dict(c,hop=True,night=bands),1080,False,False,lambda b:True)[0]
        self.assertEqual(choose(['20','10']),'10')
        self.assertEqual(choose(['20']),'20')
        self.assertIsNone(choose([]))
        s=station.parse('0100 -23 0.2 14.097100 0 G4ABC IO91 37',3600,14095600,c)
        data=packet(s,2)
        self.assertEqual(struct.unpack('!HH',data[:4]),(10,len(data)))
        self.assertIn(b'WSPR',data)
        self.assertIn(b'G4ABC',data)
        self.assertEqual(len(data)%4,0)

    async def test_dormant_station(self):
        s=self.s
        self.assertTrue(s.can_sleep())
        for key in ('monitor','armed','owner','transmitting','busy'):
            with patch.object(s,key,True):self.assertFalse(s.can_sleep(),key)
        with self.assertRaises(Exception):station.validate(dict(s.cfg,dormant=1))
        async def save(**changes):
            await s.command(dict(op='save',config=dict(s.cfg,**changes)),None)
        await save(dormant=False)
        self.assertFalse(s.can_sleep())
        legacy=s.cfg.copy()
        del legacy['dormant']
        await s.command(dict(op='save',config=legacy),None)
        self.assertFalse(s.cfg['dormant'])
        await save(dormant=True,psk=True,wsprnet=True)
        self.assertTrue(s.can_sleep())
        with patch.object(station.reports,'heard',return_value=[]) as heard:
            task=asyncio.create_task(s.refresh())
            try:
                await asyncio.sleep(.02)
                heard.assert_not_called()
                await save(lookup=True)
                self.assertFalse(s.can_sleep())
                for _ in range(50):
                    if heard.called:break
                    await asyncio.sleep(.01)
                heard.assert_called_once_with('K1ABC','FN42')
            finally:
                task.cancel()
                await asyncio.gather(task,return_exceptions=True)

    async def test_only_hidden_idle_panel_stops_heartbeat(self):
        s=self.s
        class Writer:
            def write(self,data):self.reply=json.loads(data)
            async def drain(self):pass
            def close(self):pass
        async def poll(hidden):
            reader=asyncio.StreamReader()
            writer=Writer()
            reader.feed_data((json.dumps(dict(op='poll',session=4,hidden=hidden))+'\n').encode())
            reader.feed_eof()
            await s.client(reader,writer)
            return writer.reply
        self.assertNotIn('parked',await poll(False))
        reply=await poll(True)
        self.assertTrue(reply['parked'])
        self.assertEqual(reply['session'],4)
        for op in ('monitor','calibrate','tune'):
            s.operation=op
            with patch.object(s,'monitor',True):
                self.assertNotIn('parked',await poll(True))
        s.cfg.update(lookup=True)
        self.assertNotIn('parked',await poll(True))

    async def test_monitor_wakes_idle_watchdog(self):
        s=self.s
        watchdog=asyncio.create_task(s.watchdog_delay())
        await asyncio.sleep(.01)
        self.assertFalse(watchdog.done())
        done=asyncio.Event()
        async def hold(op,band):await done.wait()
        with patch.object(s,'operate',hold):
            await s.command(dict(op='monitor'),object())
            try:
                await asyncio.wait_for(watchdog,.5)
                with patch.object(asyncio,'sleep',new_callable=AsyncMock) as pause:
                    await s.watchdog_delay()
                    pause.assert_awaited_once_with(.35)
            finally:
                done.set()
                await s.monitor
    def test_waterfall_two_wspr_tones(self):
        water=Waterfall()
        noise=random.Random(1234)
        buf=array.array('h',(int(120*math.sin(math.tau*1448*i/12000)+
                                 120*math.sin(math.tau*1449.465*i/12000)+noise.gauss(0,300))
                             for i in range(36000))).tobytes()
        rows=[row for j in range(0,len(buf),480) for row in water.add(buf[j:j+480])]
        self.assertEqual(len(rows),2)
        for row in rows:
            levels=row['levels']
            self.assertEqual(len(levels),960)
            def pixel(hz):return round((hz-1400)*959/200)
            for hz in (1448,1449.465):
                x=pixel(hz)
                self.assertGreater(levels[x],levels[pixel(1448.73)]+20)
                self.assertGreaterEqual(levels[x],levels[x+2])
                self.assertGreaterEqual(levels[x],levels[x-2])
        water.clear()
        self.assertFalse(water.baseband)

    def test_balanced(self):
        sched=station.Scheduler(random.Random(5))
        cfg=dict(self.s.cfg,hop=True,pct=20,rxonly=['160'])
        self.assertTrue(cfg['balanced'])
        for phase in ('bands','night','dawn','dusk'):
            cfg[phase]=['80','40','20','160','30']
        tx=[]
        for i in range(600):
            b,on=sched.plan(cfg,i*120,True,False,lambda b:b!='30')
            if on:
                tx.append((i,b))
                sched.completed(b)
        self.assertEqual(len(tx),120)
        self.assertTrue(all(4<=b[0]-a[0]<=6 for a,b in zip(tx,tx[1:])))
        for i in range(0,len(tx),3):
            self.assertEqual({b for _,b in tx[i:i+3]},{'80','40','20'})
        cfg['pct']=0
        sched.reset()
        for i in range(120):
            self.assertFalse(sched.plan(cfg,i*120,True,False,lambda b:True)[1])
        b,on=sched.plan(cfg,0,True,True,lambda b:b=='40')
        self.assertEqual((b,on),('40',True))
        self.assertFalse(sched.plan(cfg,0,False,True,lambda b:True)[1])
        cfg['pct']=100
        sched.reset()
        self.assertFalse(sched.plan(cfg,0,True,False,lambda b:False)[1])
        self.assertEqual(sched.plan(cfg,0,True,False,lambda b:b=='80'),('80',True))
        cfg['balanced']=False
        self.assertEqual(sched.plan(cfg,0,True,False,lambda b:True),('160',False))
        for pct in (0,1,20,26,33,50,65,100):
            self.assertEqual(len(station.wsjtx_table(pct,random.Random(1))),60)

    async def test_report_workers(self):
        s=self.s
        s.cfg.update(psk=True,wsprnet=True)
        spot=dict(rx_sign='K1ABC',rx_loc='FN42',epoch=time.time())
        def upload(dest,spot,seq):
            return 'ok' if dest=='wsprnet' else 'sent'
        with patch.object(station.reports,'upload',upload):
            tasks=[asyncio.create_task(s.uploads(dest)) for dest in s.queues]
            try:
                await asyncio.sleep(.01)
                for q in s.queues.values():
                    q.put_nowait(spot)
                for q in s.queues.values():
                    await asyncio.wait_for(q.join(),2)
                self.assertEqual(s.net,{'wsprnet':'ok 1','psk':'sent 1'})
            finally:
                for t in tasks:t.cancel()
                await asyncio.gather(*tasks,return_exceptions=True)

    async def exercise(self,simulate,full=False,op='send'):
        s=self.s
        slot=(int(time.time())//120+1)*120
        # Simulate UTC from the same elapsed clock as the mock radio so
        # host wall-clock corrections cannot move the simulated slot.
        shift=slot-time.monotonic()-4
        async def ping():
            while True:
                s.heartbeat=time.monotonic()
                await asyncio.sleep(.25)
        p=asyncio.create_task(ping())
        s.armed=True
        try:
            with patch('time.time',lambda:time.monotonic()+shift),patch.object(k4,'clock_synced',AsyncMock(return_value=True)),patch.object(k4,'raw_cat',self.k.cat):
                s.owner=b=Burst(s,s.link.dial,op,slot)
                s.heartbeat=time.monotonic()
                b.task=asyncio.create_task(b.run())
                if simulate:
                    await asyncio.sleep(6)
                    simulate()
                await asyncio.wait_for(b.task,130 if full else 20)
                return b
        finally:
            p.cancel()
            await asyncio.gather(p,return_exceptions=True)

    async def test_inhibit(self):
        self.s.shared.current.inhibit=1
        b=await self.exercise(None)
        self.assertIn('inhibit',b.error)
        self.assertEqual(self.k.frames,0)

    async def test_halt(self):
        b=await self.exercise(lambda:setattr(self.s,'armed',False))
        self.assertGreater(self.k.frames,0,b.error)
        self.assertEqual(self.k.values['TQ'],'0')
        self.assertFalse(b.ownership.path.exists())
        self.assertEqual(b.error,'TX halted')

    async def test_calibrate(self):
        b=await self.exercise(None,op='calibrate')
        self.assertIsNone(b.error)
        self.assertEqual(self.k.values['TS'],'0')
        self.assertEqual(self.k.values['TQ'],'0')
        self.assertEqual(self.s.attempt['20m']['state'],'calibrated')
        self.assertEqual(self.s.calibration()['state'],'saved')
        self.assertGreater(self.s.calibration()['alc'],0)

    async def test_independent_calibration_band(self):
        s=self.s
        saved=s.cfg.copy()
        client=object()
        for invalid in ('60',None,40):
            with self.assertRaises(k4.Fault):
                await s.command(dict(op='calibrate',band=invalid),client)
        self.assertEqual(s.snapshot(None,'40')['preview']['state'],'missing')
        self.k.values.update(FA='00007038600')
        async def tune(link,band):
            self.assertEqual(band,'40')
            link.dial=station.DIALS[band]
        async def connect(link):
            pass
        async def close(link):
            pass
        offset=time.time()-time.monotonic()
        with patch('time.time',lambda:time.monotonic()+offset),patch.object(Link,'tune',tune),patch.object(Link,'connect',connect),patch.object(Link,'close',close),patch.object(k4,'raw_cat',self.k.cat):
            await s.command(dict(op='calibrate',band='40'),client)
            self.assertTrue(s.snapshot(None)['calibration']['running'])
            task=s.monitor
            while not task.done():
                await s.command(dict(op='poll'),client)
                await asyncio.sleep(.2)
            await task
        self.assertEqual(s.status,'Calibration saved for 40m')
        self.assertEqual(s.cfg,saved)
        self.assertEqual(s.band,'20')
        self.assertEqual(s.calibration()['state'],'saved')
        self.assertEqual(s.snapshot(None,'40')['preview']['state'],'saved')
        self.assertEqual(s.snapshot(None,'80')['preview']['state'],'missing')
        self.assertEqual(self.k.values['TQ'],'0')

    async def test_measurement_matches_current_inputs(self):
        s=self.s
        s.controller=object()
        s.operation='monitor'
        s.monitor=True
        with patch.object(k4,'raw_cat',self.k.cat):
            await s.check_inputs()
            self.assertEqual(s.calibration()['state'],'measured')
            self.k.values['MG']='002'
            with self.assertRaises(k4.Fault):
                await s.command({'op':'arm'},s.controller)
            self.assertFalse(s.armed)
            self.assertEqual(s.calibration()['state'],'mismatch')
            s.band='40'
            self.assertEqual(s.calibration()['state'],'missing')

    @unittest.skipIf(os.name=='nt','K4 private sockets require Linux')
    async def test_private_login(self):
        s=self.s
        busy=False
        async def request(op,**fields):
            r,w=await asyncio.open_unix_connection(str(s.root/'auth.sock'))
            w.write(json.dumps(dict(op=op,**fields)).encode()+b'\n')
            reply=json.loads(await r.readline())
            w.close()
            await w.wait_closed()
            self.assertNotIn('digest',reply)
            return reply
        async with s.login.serve(lambda:busy,s.login_changed):
            self.assertTrue((await request('save',digest='a'*96))['saved'])
            busy=True
            self.assertFalse((await request('forget'))['ok'])
            self.assertFalse((await request('save',digest='b'*96))['ok'])
            self.assertEqual(s.login.read(),b'a'*96)
            busy=False
            self.assertTrue((await request('save',digest='b'*96))['ok'])
            self.assertEqual(s.login.read(),b'b'*96)
            self.assertFalse((await request('forget'))['saved'])
            self.assertIsNone(s.login.read())

    @unittest.skipUnless(os.getenv('FULL_WSPR'),'set FULL_WSPR for real-time simulation')
    async def test_full(self):
        b=await self.exercise(None,True)
        self.assertIsNone(b.error)
        self.assertGreater(self.k.frames,5500)
        self.assertEqual(self.k.values['TQ'],'0')
        self.assertFalse(b.ownership.path.exists())

if __name__=='__main__':
    unittest.main()
