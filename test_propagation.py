"""Offline regression checks. On the target hfbench.py also tests the native model."""
import asyncio
import calendar
import hashlib
import io
import json
import time
import unittest
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch
import openings
import worldservice as w
import propagation as hf

class Planning(unittest.TestCase):
    def setUp(self):
        tmp=TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.c=w.Cache(Path(tmp.name))
        self.c.panel(self,True)  # Simulate an open prediction panel with feeds off.
        self.addCleanup(self.c.db.close)
        self.now=int(time.time())
        self.c.hf.ready=set(hf.window(self.now)[0])
        self.cfg=dict(w.DEFAULT,grid='DM14',solar=False,hf=dict(hf.DEFAULT,sun=60))
        self.c.save(self.cfg)

    def req(self,**kwargs):
        return self.c.request(dict(dict(op='hf',view='Reliability',band='20',token='M0'),**kwargs))['hf']

    def test_region_points(self):
        self.assertEqual(len(hf.TARGETS),len(openings.ALERT_REGIONS)-1)
        self.assertEqual([openings.region_for(g) for g in hf.TARGETS],list(openings.ALERT_REGIONS[:-1]))

    def table_fixture(self):
        folder=self.c.hf.folder
        folder.mkdir()
        self.c.hf.ready.clear()
        root=folder.parent
        override=patch.object(hf,'DATA',root)
        override.start()
        self.addCleanup(override.stop)
        (root/hf.DECILES).write_bytes(hf.DECILES.encode())
        names=[hf.DECILES]+[n for m in range(1,13) for n in hf.month_files(m)]
        hashes={n:hashlib.sha256(n.encode()).hexdigest() for n in names}
        (root/'hfdata.json').write_text(json.dumps(dict(hashes,revision='pinned')))
        return folder

    def test_rolling_storage(self):
        folder=self.table_fixture()
        dec=calendar.timegm((2026,12,31,23,0,0))
        self.assertEqual(hf.window(dec),((12,1),dec+3600))
        self.assertEqual(hf.window(calendar.timegm((2028,2,29,0,0,0)))[0],(2,3))
        for name in ('ionos11.bin','COEFF11W.txt','keep','ionos12.bin.part','COEFF04W.txt.part'):
            (folder/name).write_bytes(b'old')
        def download(url,timeout):
            self.assertTrue(url.startswith(hf.ORIGIN+'pinned/P372/Data/'))
            return io.BytesIO(url.split('/')[-1].encode())
        with patch.object(hf.urllib.request,'urlopen',side_effect=download) as get:
            asyncio.run(self.c.hf.rotate((12,1)))
            self.assertEqual(self.c.hf.ready,{12,1})
            self.assertEqual(get.call_count,4)
            asyncio.run(self.c.hf.rotate((12,1)))
            self.assertEqual(get.call_count,4)
            asyncio.run(self.c.hf.rotate((1,2)))
            self.assertEqual(get.call_count,6)
            self.assertEqual(self.c.hf.ready,{1,2})
            self.assertEqual({f.name for f in folder.iterdir()},
                             {'keep',hf.DECILES,*hf.month_files(1),*hf.month_files(2)})

    def test_offline_month_boundary(self):
        folder=self.table_fixture()
        for name in (*hf.month_files(11),*hf.month_files(12)):(folder/name).write_bytes(name.encode())
        self.c.hf.ready={11,12}
        with patch.object(hf.urllib.request,'urlopen',side_effect=OSError('offline')) as get,patch('builtins.print'):
            asyncio.run(self.c.hf.rotate((12,1)))
            self.assertEqual(get.call_count,1)
            self.assertEqual(self.c.hf.ready,{12})
            self.assertEqual({f.name for f in folder.iterdir()},{hf.DECILES,*hf.month_files(12)})
            with patch.object(hf.time,'time',return_value=calendar.timegm((2026,12,31,23,0,0))):
                self.assertIn('waiting',self.req(lat=37,lon=10,arc='Short'))
                key=next(iter(self.c.hf.pending))
                with patch.object(hf,'circuit',return_value=[[50,1,2,3,4,5,0]]):
                    hours=hf.point(*key[1:])['hours']
                self.assertEqual(hours[0][0][0],50)
                self.assertTrue(all(row==[[]]*10 for row in hours[1:]))
                self.assertIn('error',self.req(view='Forecast',hour=1))
            asyncio.run(self.c.hf.rotate((4,5)))
            self.assertEqual(self.c.hf.ready,set())
            self.assertEqual({f.name for f in folder.iterdir()},{hf.DECILES})
            for _ in range(5):self.assertIn('error',self.req())
            # A single failed request ends a pass even when both months are missing.
            self.assertEqual(get.call_count,2)

    def test_repair_intervals_and_idle_io(self):
        folder=self.table_fixture()
        runner=self.c.hf
        months=(12,1)
        def download(url,timeout):return io.BytesIO(url.split('/')[-1].encode())
        with patch.object(hf.urllib.request,'urlopen',side_effect=download) as get:
            asyncio.run(runner.rotate(months))
            self.assertEqual(runner.check_interval(months),43200)
            with patch.object(hf,'valid_file',side_effect=AssertionError('Unnecessary cache read')) as read:
                asyncio.run(runner.rotate(months))
                read.assert_not_called()
            self.assertEqual(get.call_count,4)
            (folder/'COEFF01W.txt').unlink()
            get.side_effect=OSError('offline')
            with patch('builtins.print'):
                asyncio.run(runner.rotate(months))
                self.assertEqual(runner.ready,{12})
                self.assertEqual(runner.check_interval(months),43200)
                (folder/'ionos12.bin').write_bytes(b'corrupt')
                asyncio.run(runner.rotate(months))
                self.assertFalse(runner.ready)
                self.assertEqual(runner.check_interval(months),10800)
            self.assertEqual(get.call_count,6)
            get.side_effect=download
            asyncio.run(runner.rotate(months))
            self.assertEqual(get.call_count,8)
            self.assertEqual(runner.ready,{12,1})
            self.assertEqual((folder/'ionos12.bin').read_bytes(),b'ionos12.bin')
            self.assertFalse(list(folder.glob('*.part')))

    def test_defer_download_during_station_activity(self):
        folder=self.table_fixture()
        for busy in ({'tx':True},{'tx_locked':True},{'calibration':{'running':True}}):
            self.assertTrue(hf.station_busy(busy,35,40))
        for t in (0,4,80,112):self.assertTrue(hf.station_busy({'monitoring':True},t,40))
        self.assertFalse(hf.station_busy({'monitoring':True},45,40))
        self.c.station['tx']=True
        async def wait(seconds):
            self.assertFalse(get.called)
            self.c.station['tx']=False
        def download(url,timeout):return io.BytesIO(url.split('/')[-1].encode())
        with patch.object(hf.urllib.request,'urlopen',side_effect=download) as get,patch.object(hf.asyncio,'sleep',wait):
            asyncio.run(self.c.hf.rotate(hf.window(time.time())[0]))
            self.assertEqual(get.call_count,4)
            self.assertEqual(len(list(folder.iterdir())),5)

    def test_stream_guard(self):
        folder=self.table_fixture()
        path=folder/'COEFF01W.txt'
        path.write_bytes(b'good')
        payload=bytes(300001)
        with self.assertRaisesRegex(ValueError,'Oversize'):
            hf.store_table(path,io.BytesIO(payload),hashlib.sha256(payload).hexdigest())
        self.assertEqual(path.read_bytes(),b'good')
        self.assertFalse(list(folder.glob('*.part')))

    def test_dst_offsets_in_path(self):
        now=calendar.timegm((2026,11,1,8,0,0))
        self.c.hf.ready={11,12}
        with patch.object(hf.time,'time',return_value=now):
            dest=dict(lat=35.7,lon=139.7,arc='Short')
            self.req(**dest)
            self.c.hf.done[next(iter(self.c.hf.pending))]=dict(hours=[],luf=0)
            reply=self.req(**dest)
            self.assertEqual(reply['offsets'],[-25200]+[-28800]*24)

    def test_damaged_month(self):
        folder=self.table_fixture()
        with patch.object(hf.urllib.request,'urlopen',side_effect=lambda *a,**k:io.BytesIO(b'truncated')),patch('builtins.print'):
            asyncio.run(self.c.hf.rotate((2,3)))
        self.assertFalse(self.c.hf.ready)
        self.assertEqual({p.name for p in folder.iterdir()},{hf.DECILES})

    def test_validate(self):
        for k,val in [('watts',-1),('mode','AM'),('arc','invalid'),('height',-1),('sun',312),('sun',True),('types',['bad'])]:
            with self.assertRaises(ValueError):hf.validate(dict(hf.DEFAULT,**{k:val}))
        for r in (dict(band='6'),dict(band='0'),dict(hour=24),dict(lat=90,lon=20,arc='Short'),dict(view='xyz')):
            self.assertIn('error',self.req(**r))
        self.assertFalse(self.c.hf.pending)

    def test_upgrade_and_daily_input(self):
        self.c.save({k:v for k,v in self.cfg.items() if k!='hf'})
        self.assertEqual(self.c.cfg['hf']['sun'],60)
        month=time.strftime('%Y-%m',time.gmtime())
        self.c.save(dict(self.cfg,hf=hf.DEFAULT))
        self.assertIn('error',self.req())
        with patch.object(w.f,'get',return_value=(json.dumps([{'time-tag':month,'predicted_ssn':112.3}]),{})):
            data=hf.sunspots()
            self.assertEqual(data['months'][month],67)
            self.c.record('sunspots',data)
        self.assertEqual(self.req()['ssn'],67)
        self.assertEqual(self.req()['solar'],'Cached')

    def test_power_readback(self):
        for response,watts in [(b'PC050L;',5),(b'PC110H;',110),(b'PC001L;',.1)]:
            with patch.object(hf.socket,'create_connection') as sock:
                peer=sock.return_value.__enter__.return_value
                peer.recv.return_value=response
                self.assertEqual(hf.power(),watts)
                peer.sendall.assert_called_once_with(b'K41;PC;')
        self.c.save(dict(self.cfg,hf=dict(hf.DEFAULT,sun=60,watts=0)))
        self.assertIn('error',self.req())
        self.c.hf.watts=5
        self.assertEqual(self.req()['watts'],5)

    def test_cache_and_hourly_order(self):
        self.assertIn('waiting',self.req())
        jobs=self.c.hf.pending
        key=next(iter(jobs))
        self.assertEqual(key[-1],10)
        self.c.hf.done[key]=('abc','sample')
        self.assertEqual(self.req()['pixels'],'sample')
        self.assertNotIn('pixels',self.req(digest='abc'))
        self.assertEqual(self.req(view='Signal')['digest'],'abc')
        self.req(view='Forecast',hour=23)
        self.assertEqual(len(set(k[2] for k in jobs)),24)
        self.req(lat=30,lon=170,arc='Long')
        self.assertEqual(min(jobs,key=lambda k:jobs[k][0])[0],'point')
        self.c.save(dict(self.cfg,hf=dict(hf.DEFAULT,mode='FT8',sun=60)))
        self.assertNotIn('digest',self.req())

    def test_idle_forecast_prepares_one_extra_hour(self):
        self.req(view='Forecast',hour=23,slideshow=True)
        start=self.now//3600*3600
        self.assertEqual({k[2] for k in self.c.hf.pending},{start+23*3600,start})

    def test_modes_best_and_both(self):
        def calc(pro,t,b,arc,pts):
            return [[80 if b in (4,6) else 10,17,-82,12,15,(b+arc if b in (4,6) else -5),arc]]
        with patch.object(hf,'circuit',side_effect=calc):
            pro=hf.profile(self.c,self.now)[:-1]+('Both',)
            self.assertEqual(hf.tile(pro,self.now,'Best',10,0,1),bytes([80,145,118,7]))
            self.assertEqual(hf.tile(pro,self.now,('30','20'),10,0,1)[3],5)
            self.assertEqual(hf.tile(pro,self.now,('40','20'),10,0,1)[3],0)
            self.assertEqual(hf.tile(pro,self.now,'20',10,0,1)[3],0)
            self.assertEqual(hf.regional([pro],self.now,[('Japan','PM95')],1,['17'])['17|Japan'][1][0][6],1)

    def test_best_display_filter_cache(self):
        for invalid in ([],['20'],['40','40'],['20','6'],'20',['15','80']):
            self.assertIn('error',self.req(view='Best',bands=invalid))
        for picks in (['40','20'],['60','10'],list(hf.BANDS)):
            self.assertIn('waiting',self.req(view='Best',bands=picks))
        keys={key[3]:key for key in self.c.hf.pending}
        self.assertEqual(set(keys),{('40','20'),('60','10'),'Best'})
        self.c.hf.done[keys['40','20']]=('sample','filtered')
        self.assertEqual(self.req(view='Best',bands=['40','20'])['pixels'],'filtered')
        self.assertNotIn('pixels',self.req(view='Best',bands=['60','10']))
        self.assertNotIn('pixels',self.req(view='Best'))

    def prepare(self,types,values):
        self.c.save(dict(self.cfg,alerts=True,alertBands=['20'],alertRegions=['Japan & Korea'],
                         hf=dict(self.cfg['hf'],types=types,lead=1)))
        self.c.hf.regime=self.c.hf.region_key(self.now)
        scores=[[v,8,-95,18,20,6,0] for v in values]
        self.c.hf.samples={'20|Japan & Korea':('PM95',scores)}

    def test_suppression_and_window(self):
        self.assertIsNone(self.c.hf.region_key(self.now))
        self.prepare(['Predicted'],[20,90])
        openings.evaluate(self.c,self.now)
        item=next(iter(self.c.alerts.values()))
        self.assertEqual(item['forecast'],self.now//3600*3600+3600)
        self.c.request(dict(op='ackAll',through=item['id']))
        self.c.hf.regime=self.c.hf.region_key(self.now+3600)
        openings.evaluate(self.c,self.now+3600)
        self.assertEqual(len(self.c.alerts),1)
        self.assertFalse(next(iter(self.c.alerts.values()))['unread'])
        self.prepare(['Window'],[50,95]+[80]*22)
        self.assertEqual(next(hf.signals(self.c,self.now))[1]['status'],'Window')

    def test_evidence(self):
        base=dict(epoch=self.now-100,tx_loc='PM95',rx_loc='DM14',freq=14097100,rx_sign='K1ABC')
        self.c.station=dict(config=dict(call='K1ABC',grid='DM14'),paths=[dict(base,tx_sign='JA1ABC')]*4)
        for score,expected in [(10,'Unexpected'),(90,'Confirmed')]:
            self.prepare([expected],[score,score])
            self.assertFalse(list(hf.signals(self.c,self.now)))
            self.c.station['paths']=[dict(base,tx_sign='JA%dABC'%i) for i in range(1,4)]
            result=list(hf.signals(self.c,self.now))
            self.assertEqual(result[0][1]['status'],expected)
            self.assertEqual(len(result[0][2]),3)
            self.c.station['paths']=[dict(base,tx_sign='JA1ABC')]*4
