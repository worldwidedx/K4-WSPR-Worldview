import asyncio
import json
import tempfile
import time
import unittest
from datetime import datetime,timezone
from pathlib import Path
from unittest.mock import AsyncMock,patch
import worldservice as w
import worldfeeds as f
import hdmi

class WorldTest(unittest.TestCase):
    def test_hdmi(self):
        text="""eDP-1 connected primary 1024x600+1280+0 (normal)
HDMI-1 connected 1280x720+0+0 (normal)
   1920x1080i    60.00
   1920x1080     50.00 59.94 60.00
   1280x720      48.00*+ 60.00
"""
        old=hdmi.layout(text)
        self.assertEqual(old,('eDP-1','HDMI-1',(1280,720,48.,''),(1920,1080,60.,'')))
        self.assertIsNone(hdmi.layout(text.replace('+1280+0','+0+0')))
        self.assertIsNone(hdmi.layout(text.replace('HDMI-1 connected','HDMI-1 disconnected')))
        self.assertEqual(hdmi.layout(text+'   3840x2160    30.00\n')[3][:2],(3840,2160))
        active=(*old[:2],old[3],old[3])
        for last in (active,None):
            with patch.object(hdmi,'query',side_effect=[old,active,last]),patch.object(hdmi,'switch') as switch,patch.object(hdmi,'run'),patch.object(hdmi.sys,'stdin'):
                hdmi.native_map()
                self.assertEqual(switch.call_count,2 if last else 1)
                self.assertEqual(switch.call_args[0][-1],old[2] if last else old[3])
    def test_multihop(self):
        targets=[['dateline',-161,0],['long',-10,0],['antipodal',-4,0]]
        routes=f.multihop(0,175,targets,lambda lat,lon:(4,13))
        self.assertEqual([r[3] for r in routes],[1,7,7])
        self.assertTrue(all(0<r[4]<=13 and r[2]/r[3]<=3000 for r in routes))
        self.assertEqual(f.multihop(0,175,targets,lambda *p:(0,0)),[])
        points=[]
        def weak(lat,lon):
            points.append(lon)
            return (3,9) if len(points)==2 else (6,18)
        row=f.multihop(0,0,[['east',78,0]],weak)[0]
        self.assertEqual(row[3],3)
        self.assertAlmostEqual(row[4],f.limit(3,9,78*111.195/3),places=2)
        self.assertEqual([round(v) for v in points],[13,39,65])
        data=f.route_weather('JJ00',[row],{'drap':{'cells':[[55]*90]*90},
             'aurora':{'cells':[[42]*180]*90}},1798080000)[0]
        self.assertEqual(data[7:9],[55,42])
        self.assertTrue(0<=data[10]<=1)
        self.assertEqual(f.route_weather('JJ00',[row],{},1798080000)[0][7:9],[-1,-1])

    def test_spatial(self):
        levels={4:[(-179,80),(0,0),(180,-81)],7:[(170,79),(12,-5),(-155,-83)]}
        fast=f.spatial(levels)
        for lat in (-89,-82,-15,0,10,77,89):
            for lon in range(-180,181,9):
                self.assertAlmostEqual(fast(lat,lon),f.interpolate(levels,lat,lon))

    def test_remove_manual_tab(self):
        show=dict(w.DEFAULT['mainShow'],mode='Rotate',maps=list(w.MAPS),seconds=15)
        previous=dict(w.DEFAULT,main='WorldView',idle=1,mainShow=show,mainFull=True,external='K4')
        with self.c.db:self.c.write('settings',dict(previous,manualShow=w.DEFAULT['externalShow'],manualFull=False,view='Maps'))
        c=w.Cache(self.path)
        self.addCleanup(c.db.close)
        self.assertEqual(c.cfg,dict(previous,view='WSPR'))
        self.assertEqual(c.request(dict(op='display',screen='main')),dict(main='WorldView',delay=1,full=True))
        self.assertEqual(c.request(dict(op='display')),dict(external='K4',delay=0))

    def test_map_programs(self):
        old=dict(w.DEFAULT,view='WSPR',band='20')
        del old['mainShow'],old['externalShow']
        with self.c.db:self.c.write('settings',old)
        c=w.Cache(self.path)
        self.addCleanup(c.db.close)
        self.assertEqual(c.cfg['mainShow']['maps'],['WSPR'])
        show=dict(c.cfg['externalShow'],mode='Adaptive',maps=list(w.MAPS),band='Rotate')
        c.save(dict(c.cfg,externalShow=show))
        c.save(old)
        self.assertEqual(c.cfg['externalShow'],show)
        legacy=dict(show,choose=None,events=None)
        reply=c.request(dict(op='settings',settings=dict(c.cfg,externalShow=legacy,mainShow=legacy)))
        self.assertTrue(reply['settingsSaved'])
        self.assertEqual(reply['settings']['externalShow'],show)
        self.assertEqual(c.read('settings',{})['mainShow'],show)
        for invalid in (dict(events=True),dict(choose='20'),dict(extra=None)):
            with self.assertRaises(ValueError):c.save(dict(c.cfg,externalShow=dict(show,**invalid)))
        for v in (dict(maps=[]),dict(maps=['Paths','Paths']),dict(mode='Fixed'),
                  dict(maps=['Chart']),dict(seconds=0),dict(triggers=['spam']),dict(overlay=1)):
            with self.assertRaises(ValueError):c.save(dict(c.cfg,externalShow=dict(show,**v)))
    def test_independent_worldview_bands(self):
        def legacy(band):
            return dict(mode='Rotate',maps=['WSPR','Signal'],seconds=15,band=band,skip=False,overlay=True,triggers=[])
        for live,prediction in (('All','20'),('6','20'),('40','40'),('Follow','Follow'),('Rotate','Rotate')):
            with self.c.db:self.c.write('settings',dict(w.DEFAULT,mainShow=legacy(live),externalShow=legacy('All')))
            c=w.Cache(self.path)
            self.addCleanup(c.db.close)
            self.assertEqual((c.cfg['mainShow']['band'],c.cfg['mainShow']['hfBand']),(live,prediction))
            self.assertEqual(c.cfg['externalShow']['hfBand'],'20')
            self.assertEqual(c.cfg['mainShow']['liveBands'],list(w.LIVE_ROTATION))
            if live=='Rotate':self.assertEqual(c.cfg['mainShow']['hfBands'],list(w.LIVE_ROTATION))
        show=dict(c.cfg['externalShow'],hfBand='Rotate',hfBands=['40','15','10'],limitHF=True,
                  band='Rotate',liveBands=['20','6'])
        other=dict(c.cfg['mainShow'],hfBand='60',band='40',hfBands=['160','60'])
        c.save(dict(c.cfg,externalShow=show,mainShow=other))
        c.save(dict(c.cfg,externalShow=legacy('Rotate')))
        reloaded=w.Cache(self.path)
        self.addCleanup(reloaded.db.close)
        self.assertEqual(reloaded.cfg['externalShow'],show)
        self.assertEqual(reloaded.cfg['mainShow'],other)
        self.assertEqual(reloaded.cfg['alertBands'],w.DEFAULT['alertBands'])
        for bad in [dict(hfBand='All'),dict(hfBand='6'),dict(limitHF=1),dict(hfBands=['20','6']),
                    dict(liveBands=['60','20']),dict(hfBands=['20','20']),dict(hfBands=['40']),
                    dict(liveBands=[]),dict(hfBands=['10','80']),dict(liveBands=['20',None])]:
            with self.assertRaises(ValueError):c.save(dict(c.cfg,externalShow=dict(show,**bad)))
        self.assertEqual(c.cfg['externalShow'],show)

    def test_follow_hf_read_only(self):
        for hz,band in [(5357000,'60'),(7150000,'40'),(50092000,'6'),(15500000,'')]:
            with patch.object(w.socket,'create_connection') as conn:
                radio=conn.return_value.__enter__.return_value
                radio.recv.return_value=('FA%011d;'%hz).encode()
                self.assertEqual(w.cat_band(),band)
                radio.sendall.assert_called_once_with(b'FA;')

    def test_station_clock(self):
        def clock(grid,stamp):
            return w.station_clock(grid,int(datetime.fromisoformat(stamp).replace(tzinfo=timezone.utc).timestamp()))
        for stamp,offset in [('2026-03-08T09:59:59',-8),('2026-03-08T10:00:00',-7),
                             ('2026-11-01T08:59:59',-7),('2026-11-01T09:00:00',-8)]:
            self.assertEqual(clock('DM14',stamp),('America/Los_Angeles',offset*3600))
        for grid,winter,summer in [('DM33',-420,-420),('QF56',660,600),('ML88',330,330),
                                   ('IO91',0,60),('DM22AA',-480,-420),('DM22XX',-420,-420)]:
            self.assertEqual(clock(grid,'2026-01-10')[1],winter*60)
            self.assertEqual(clock(grid,'2026-07-10')[1],summer*60)
        self.assertEqual(clock('','2026-01-10'),('',None))
        self.assertEqual(clock('XX99','2026-01-10'),('',None))
        self.c.grid='DM14'
        with patch.object(w.time,'time',return_value=1798080000):
            self.assertEqual(self.c.snapshot(self.c.version)['utcOffset'],-28800)

    def setUp(self):
        self.folder=tempfile.TemporaryDirectory()
        self.addCleanup(self.folder.cleanup)
        self.path=Path(self.folder.name)
        self.c=w.Cache(self.path)
        self.addCleanup(self.c.db.close)

    def test_large_inbox(self):
        c=self.c
        c.alerts={str(i):dict(id=i,first=i,last=i,current=False,unread=i>58) for i in range(1,1308)}
        c.sequence=1307
        c.persist_alerts()
        snapshot=c.snapshot(-1)
        self.assertEqual(sum(r['unread'] for r in snapshot['inbox']),1249)
        c.sequence+=1
        c.alerts['new']=dict(id=c.sequence,first=c.sequence,last=c.sequence,current=True,unread=True)
        response=c.request(dict(op='ackAll',through=1307,rev=snapshot['rev']))
        self.assertEqual([r['id'] for r in response['inbox'] if r['unread']],[1308])
        self.assertEqual(len(response['inbox']),1308)
        self.assertTrue(c.read('inbox',{})['new']['unread'])
        self.assertFalse(c.read('inbox',{})['1307']['unread'])
        for r in c.alerts.values():r['unread']=True
        c.request(dict(op='ack',ids=list(range(1,1308))))
        self.assertEqual([r['id'] for r in c.alerts.values() if r['unread']],[1308])
        c.request(dict(op='ackAll',through=1308))
        self.assertFalse(any(r['unread'] for r in c.read('inbox',{}).values()))

    def test_failed_ack(self):
        c=self.c
        c.alerts={'test':dict(id=1,first=1,unread=True)}
        for bad in [None,True,-1,'1']:
            with self.assertRaises(ValueError):c.request(dict(op='ackAll',through=bad))
        with patch.object(c,'write',side_effect=w.sqlite3.OperationalError('full')):
            with self.assertRaisesRegex(ValueError,'Could not save'):
                c.request(dict(op='ackAll',through=1))
        self.assertTrue(c.alerts['test']['unread'])

    def test_clear_history(self):
        c=self.c
        c.sequence=1342
        c.alerts={str(i):dict(id=i,first=i,last=i,current=i<=2,unread=i%2==0)
                  for i in range(1,c.sequence+1)}
        c.db.executemany('INSERT INTO evidence VALUES (?,?)',((i,b'proof') for i in range(1,1343)))
        c.persist_alerts()
        token=c.snapshot(-1)['historyToken']
        before=c.version
        for wrong in [None,'',token+'x']:
            with self.assertRaises(ValueError):c.request(dict(op='clearHistory',token=wrong))
        c.alerts['3']['current']=True
        with self.assertRaisesRegex(ValueError,'changed'):c.request(dict(op='clearHistory',token=token))
        c.alerts['3']['current']=False
        c.alerts['4']['unread']=False
        with self.assertRaisesRegex(ValueError,'changed'):c.request(dict(op='clearHistory',token=token))
        c.alerts['4']['unread']=True
        with patch.object(c,'write',side_effect=w.sqlite3.OperationalError('full')):
            with self.assertRaisesRegex(ValueError,'No alerts were deleted'):
                c.request(dict(op='clearHistory',token=token))
        self.assertEqual(c.version,before)
        self.assertEqual(c.db.execute('select count(*) from evidence').fetchone()[0],1342)
        self.assertEqual(len(c.alerts),1342)
        reply=c.request(dict(op='clearHistory',token=token))
        self.assertEqual(reply['historyCleared'],1340)
        self.assertEqual(reply['historyToken'],'')
        self.assertEqual(len(reply['inbox']),2)
        restored=w.Cache(self.path)
        self.addCleanup(restored.db.close)
        self.assertEqual(restored.sequence,1342)
        self.assertEqual(set(restored.alerts),{'1','2'})
        self.assertTrue(restored.alerts['2']['unread'])
        self.assertFalse(restored.alerts['1']['unread'])
        self.assertEqual(list(restored.db.execute('SELECT id FROM evidence ORDER BY id')),[(1,),(2,)])
        with self.assertRaises(ValueError):restored.request(dict(op='clearHistory',token=token))

    def test_offline(self):
        state=self.c.request({'op':'open'})
        self.assertEqual(state['paths'],[])
        self.assertFalse(self.c.enabled('regional'))
        self.assertTrue(self.c.enabled('sensors'))
        self.c.save(dict(w.DEFAULT,grid='FN31',solar=False,units='mi'))
        rev=self.c.version
        self.c.request({'op':'close','position':[2,-.2,-.3]})
        self.assertEqual(self.c.request(dict(op='poll',rev=rev))['position'],[2,-.2,-.3])
        c=w.Cache(self.path)
        self.addCleanup(c.db.close)
        self.assertEqual(c.grid,'FN31')
        self.assertFalse(c.enabled('model'))
        self.assertEqual(c.snapshot(-1)['position'],[2,-.2,-.3])
        self.assertNotIn('feeds',c.snapshot(c.version))
        for op in ('tx','monitor','tune','halt','save'):
            with self.assertRaises(ValueError):c.request({'op':op})

    def test_history(self):
        c=self.c
        c.save(dict(w.DEFAULT,grid='FN31',regional=True))
        t=int(time.time())
        r=dict(tx_sign='K1ABC',rx_sign='W1ABC',epoch=t-60,freq=14097100)
        c.record('regional',dict(epoch=t,spots=[r,r,dict(r,epoch=t-87000)]))
        self.assertEqual(len(c.public),1)
        self.assertEqual(c.db.execute('select count(*) from spots').fetchone()[0],1)
        c.hist(t-605000,'coverage','20',4)
        c.trim()
        self.assertFalse(c.db.execute("select * from history where kind='coverage'").fetchall())
        c.setgrid('FN32')
        self.assertFalse(c.public)
        self.assertNotIn('regional',c.feeds)

    def test_regional_sample_matches_full_scan(self):
        c=self.c
        c.save(dict(w.DEFAULT,grid='FN31',regional=True))
        now=int(time.time())//900*900
        def check(cache):
            # Reference order used by both the map and the opening detector.
            groups={}
            for t,b,row in cache.db.execute('SELECT epoch,band,row FROM spots ORDER BY epoch DESC'):
                r=json.loads(row)
                groups.setdefault(t//900,{}).setdefault((b,r['tx_sign'],r['rx_sign']),r)
            buckets=[list(group.values()) for group in groups.values()]
            expected=[group[i] for i in range(max(map(len,buckets),default=0))
                      for group in buckets if i<len(group)][:2500]
            self.assertEqual(cache.public,expected)
            self.assertEqual(sum(len(v[0]) for v in cache.regional.prefixes.values()),len(expected))
        def report(i):
            return dict(tx_sign='K%d'%(i%2000),rx_sign='W1ABC',epoch=now-900*(i//3000),
                        freq=14097100 if i%3 else 7040100,snr=i)
        with patch('time.time',return_value=now):
            # Many rows have identical timestamps. Some pairs recur on a different band.
            for offset in range(0,30000,1500):
                c.record('regional',dict(epoch=now,spots=[report(i) for i in range(offset,offset+1500)]))
            check(c)
            with patch.object(c.regional,'rebuild',wraps=c.regional.rebuild) as rebuild:
                c.record('regional',dict(epoch=now,spots=[report(1),report(4000)]))
                c.record('xray',dict(epoch=now,points=[]))
                rebuild.assert_not_called()
            # Late report and newer report with the same pair, plus a partial
            # eviction from the oldest tied timestamp at the 30,000 row limit.
            c.record('regional',dict(epoch=now,spots=[dict(report(i),snr=-9) for i in (0,4010)]))
            self.assertEqual(c.db.execute('SELECT count(*) FROM spots').fetchone()[0],30000)
            check(c)
            restored=w.Cache(self.path)
            self.addCleanup(restored.db.close)
            check(restored)
        # Losing entire intervals requires reading beyond retained prefixes.
        with patch('time.time',return_value=now+86400-1800):
            c.record('xray',dict(epoch=now,points=[]))
            check(c)
            c.save(dict(c.cfg,regional=False))
            self.assertFalse(c.public)
            self.assertFalse(c.regional.prefixes)
            c.save(dict(c.cfg,regional=True))
            check(c)
        with patch('time.time',return_value=now+86401):
            c.record('xray',dict(epoch=now,points=[]))
            self.assertEqual(c.public,[])
            self.assertFalse(c.regional.prefixes)

    def test_regional_partial_expiry(self):
        c=self.c
        c.save(dict(w.DEFAULT,grid='FN31',regional=True))
        now=int(time.time())//900*900
        r=dict(tx_sign='K1ABC',rx_sign='W1ABC',epoch=now-86400+120,freq=14097100)
        keep=dict(r,tx_sign='K2ABC',epoch=r['epoch']+120)
        with patch('time.time',return_value=now):
            c.record('regional',dict(epoch=now,spots=[r,keep,dict(r,epoch=now+1),dict(r,freq=1)]))
            self.assertEqual(c.public,[keep,r])
        with patch('time.time',return_value=now+121):
            c.record('xray',dict(epoch=now,points=[]))
            self.assertEqual(c.public,[keep])

    def test_regional_overlap(self):
        c=self.c
        c.save(dict(w.DEFAULT,grid='FN31',regional=True))
        now=int(time.time())//900*900+600
        spot=dict(tx_sign='K1ABC',rx_sign='W1ABC',tx_loc='FN31',rx_loc='CM97',epoch=now-120,snr=-4,freq=14097100)
        corrected=dict(spot,snr=-8)
        future=dict(spot,epoch=now+120)
        def download(rows):
            raw='\n'.join(map(json.dumps,rows)).encode()
            with patch.object(f,'get',return_value=(raw,{})):
                return f.regional(c.grid,c.regional.previous)
        with patch('time.time',return_value=now):
            c.record('regional',download([spot,future]))
            self.assertEqual(len(c.public),1)
            self.assertNotIn('_lines',c.feeds['regional'])
            with patch.object(f,'band',wraps=f.band) as band:
                c.record('regional',download([spot]))
                band.assert_not_called()
            with patch.object(c,'write',side_effect=w.sqlite3.OperationalError('full')):
                with self.assertRaises(w.sqlite3.OperationalError):
                    c.record('regional',download([spot,corrected]))
            # The failed transaction must not suppress the corrected row on retry.
            c.record('regional',download([spot,corrected,future]))
            self.assertEqual(c.public[0]['snr'],-8)
            self.assertEqual(len(c.regional.previous),2)
        with patch('time.time',return_value=now+120):
            c.record('regional',download([spot,corrected,future]))
            self.assertEqual(c.public[0]['epoch'],now+120)
            self.assertEqual(c.db.execute('SELECT count(*) FROM spots').fetchone()[0],3)
            c.setgrid('CM97')
            self.assertFalse(c.regional.previous)
            c.record('regional',download([spot]))
            self.assertFalse(c.public[0]['nearTx'])

    def test_regional_restart_cadence(self):
        c=self.c
        c.save(dict(w.DEFAULT,grid='FN31',regional=True))
        now=int(time.time())
        c.record('regional',dict(epoch=now,spots=[]))
        c=w.Cache(self.path)
        self.addCleanup(c.db.close)
        def cycle(age,delay):
            start=c.feeds['regional']['updated']+age
            clock=[start]
            calls=[]
            async def advance(seconds):
                if calls:raise asyncio.CancelledError
                clock[0]+=seconds
            def fetch(grid,previous):
                calls.append((grid,clock[0]-start))
                return dict(epoch=clock[0],spots=[])
            with patch('time.time',side_effect=lambda:clock[0]),patch.object(f,'regional',fetch),patch('asyncio.sleep',advance):
                with self.assertRaises(asyncio.CancelledError):asyncio.run(c.collect('regional'))
            self.assertEqual(calls,[('FN31',delay)])
        cycle(233,67)
        cycle(301,0)
        cycle(-20,0)

    def test_direction(self):
        self.assertAlmostEqual(f.limit(3,10,0),3)
        self.assertAlmostEqual(f.limit(3,10,3000),10)
        self.assertLess(f.limit(3,10,1500),10)
        self.assertEqual(f.limit(0,10,3000),0)
        self.assertAlmostEqual(f.destination(0,179,90,222.39)[1],-179)
        self.assertIn('RJ90',f.nearby('AJ00'))
        with self.assertRaises(ValueError):f.regional('malformed')

    def test_feed(self):
        spot=dict(tx_sign='K1ABC',rx_sign='W1ABC',tx_loc='FN31',rx_loc='CM97',epoch=100,snr=-4,freq='14097100')
        rows=[spot,dict(spot,tx_loc='cm97',rx_loc='FN31'),dict(spot,rx_loc='XXX'),dict(spot,tx_sign='?')]
        raw=('\n'.join(map(json.dumps,rows))+'\n').encode()
        with patch.object(f,'get',return_value=(raw,{})) as fetch,patch.object(f,'nearby',wraps=f.nearby) as nearby:
            result=f.regional('FN31')
            nearby.assert_called_once_with('FN31')
            self.assertEqual([r['nearTx'] for r in result['spots']],[True,False])
            self.assertNotIn('K1ABC',fetch.call_args[0][0])
            self.assertEqual(f.band(result['spots'][0]['freq']),'20')
        with patch.object(f,'contours',return_value=(123,{})):
            with self.assertRaises(ValueError):f.model('FN31')

    def test_unattended_alerts(self):
        c=self.c
        now=int(time.time())
        c.save(dict(w.DEFAULT,grid='FN31',alerts=True))
        r=dict(tx_sign='W1ABC',rx_sign='K1ABC',tx_loc='CM97',rx_loc='FN31',epoch=now-200,freq=14097100)
        c.station=dict(config=dict(grid='FN31',call='K1ABC'),paths=[r,dict(r,freq=7040100)])
        c.evaluate()
        rows=c.snapshot(-1)['inbox']
        self.assertEqual(len(rows),2)
        self.assertTrue(all(x['current'] and x['unread'] for x in rows))
        with patch('time.time',return_value=now+3600):c.evaluate()
        restored=w.Cache(self.path)
        self.addCleanup(restored.db.close)
        self.assertTrue(all(not x['current'] and x['unread'] for x in restored.snapshot(-1)['inbox']))
        restored.station=c.station
        restored.evaluate()
        restored.request(dict(op='ack',ids=[x['id'] for x in rows]))
        newer=restored.snapshot(-1)['inbox']
        self.assertEqual(len(newer),4)
        self.assertTrue(all(x['unread']==x['current'] for x in newer))
        restored.request(dict(op='ack',ids=[newer[0]['id']]))
        restored.evaluate()
        self.assertEqual(sum(v['unread'] for v in restored.alerts.values()),1)

    def test_saved_opening(self):
        c=self.c
        now=int(time.time())
        c.save(dict(w.DEFAULT,grid='DM14',alerts=True,regional=True,alertRegional=True,alertPairs=2))
        spot=dict(tx_sign='K1ABC',rx_sign='PY1ABC',tx_loc='DM14',rx_loc='GG66',epoch=now-90,
                  freq=28126100,nearTx=True,public=True,snr=-14)
        c.public=[spot,dict(spot,rx_sign='PY2ABC'),dict(spot,rx_sign='G1ABC',rx_loc='IO91'),
                  dict(spot,rx_sign='G2ABC',rx_loc='IO91')]
        c.evaluate()
        inbox=c.snapshot(-1)['inbox']
        self.assertEqual(len(inbox),2)
        item=next(x for x in inbox if x['region']=='South America')
        ident=item['id']
        cmd=dict(op='detail',id=ident)
        before=c.request(cmd)['opening']
        self.assertEqual(len(before['reports']),2)
        self.assertEqual(len(before['context']),2)
        c.public.append(dict(spot,rx_sign='PY3ABC',epoch=now-10))
        c.evaluate()
        self.assertEqual(len(c.alerts),2)
        with patch('time.time',return_value=now+1000):c.evaluate()
        self.assertEqual(c.request(cmd)['opening']['status'],'Fading')
        c.public=[]
        c.evaluate()
        restored=w.Cache(self.path)
        self.addCleanup(restored.db.close)
        data=restored.request(cmd)['opening']
        self.assertEqual(data['status'],'Historical')
        self.assertEqual(data['first'],now-90)
        self.assertEqual(data['last'],now-10)
        self.assertEqual({s['rx_sign'] for s in data['reports']},{'PY1ABC','PY2ABC','PY3ABC'})
        self.assertNotIn('reports',restored.snapshot(-1)['inbox'][0])
        self.assertTrue(restored.request(dict(op='detail',id=-5))['opening']['missing'])

    def test_coverage_thresholds(self):
        c=self.c
        c.save(dict(w.DEFAULT,grid='FN31',alerts=True,alertF2=True))
        now=int(time.time())
        def predicted(known,strong):
            sectors=[[18]*13]*strong+[[10]*13]*(known-strong)+[[18]*12+[0]]*(24-known)
            c.feeds['model']=dict(epoch=now,sectors=sectors)
            return {key for key,_,_ in w.openings.groups(c,now)}
        self.assertNotIn('F220',predicted(8,8))
        self.assertNotIn('F220',predicted(17,17))
        self.assertNotIn('F220',predicted(18,11))
        self.assertIn('F220',predicted(18,12))
        self.assertNotIn('F26',predicted(24,24))
        dial=f.DIALS['20']
        for offset in (1250,1750):self.assertEqual(f.band(dial+offset),'20')
        for offset in (1249,1751):self.assertIsNone(f.band(dial+offset))

    def test_comparable_trends(self):
        c=self.c
        now=int(time.time())
        def record(i,rows):
            with patch.object(w.time,'time',return_value=now+600*i):
                c.record('model',dict(epoch=now+600*i,sectors=rows))
        high,low,missing=[20]*13,[10]*13,[0]*13
        record(0,[high]*12+[low]*12)
        record(1,[missing]+[high]*11+[low]*12)
        self.assertEqual(c.trend['20coverage'],0)
        record(2,[missing]+[high]*12+[low]*11)
        self.assertAlmostEqual(c.trend['20coverage'],1/23)
        record(3,[high]*12+[low]*12)
        self.assertAlmostEqual(c.trend['20coverage'],-1/23)
        record(4,[missing]*7+[high]*17)
        self.assertNotIn('20coverage',c.trend)

    def test_alert_sources(self):
        c=self.c
        now=int(time.time())
        c.feeds=dict(xray=dict(points=[[now,.00002]],epoch=now),model=dict(epoch=now,sectors=[[14.5]*13]*24))
        c.evaluate()
        self.assertFalse(c.alerts)
        c.save(dict(w.DEFAULT,grid='FN31',alerts=True,regional=True,alertRegional=True,alertF2=True,alertPairs=2))
        c.feeds['model']=dict(epoch=now,sectors=[[14.5]*13]*24)
        r=dict(tx_sign='W1ABC',rx_sign='K1ABC',tx_loc='CM97',rx_loc='FN31',epoch=now-60,freq=14097100,nearTx=False)
        c.public=[r,dict(r,rx_sign='N1ABC')]
        c.evaluate()
        self.assertEqual({v['source'] for v in c.alerts.values()},{'Regional','Elevated X-rays','Predicted F2'})

    def test_personal_rules(self):
        c=self.c
        now=int(time.time())
        c.save(dict(w.DEFAULT,grid='DM14',alerts=True,alertBands=['20'],alertRegions=['South America']))
        tx=dict(tx_sign='K1ABC',rx_sign='PY1ABC',tx_loc='DM14',rx_loc='GG66',epoch=now-30,freq=14097100)
        rx=dict(tx,tx_sign='PY1ABC',rx_sign='K1ABC',tx_loc='GG66',rx_loc='DM14')
        c.station=dict(config=dict(grid='DM14',call='K1ABC'),paths=[rx,tx,dict(tx,freq=7040100),dict(tx,rx_loc='IO91')])
        def hits():
            return [r for key,fields,items in w.openings.groups(c,now) for r in items]
        self.assertCountEqual(hits(),[rx,tx])
        c.save(dict(c.cfg,alertTx=False))
        self.assertEqual(hits(),[rx])
        c.save(dict(c.cfg,alertRx=False,alertTx=True))
        self.assertEqual(hits(),[tx])
        self.assertEqual(len(c.station['paths']),4)
        restored=w.Cache(self.path)
        self.addCleanup(restored.db.close)
        self.assertEqual(restored.cfg,c.cfg)
        self.assertEqual(restored.snapshot(-1)['alertAreas'],w.openings.ALERT_REGIONS)

    def test_regional_pairs_and_repeats(self):
        c=self.c
        now=int(time.time())
        c.save(dict(w.DEFAULT,grid='DM14',alerts=True,regional=True,alertRegional=True))
        row=dict(tx_sign='K1ABC',rx_sign='PY1ABC',tx_loc='DM14',rx_loc='GG66',epoch=now-20,freq=14097100,nearTx=True)
        c.public=[row,dict(row,epoch=now-1000),dict(row,rx_sign='PY2ABC')]
        c.evaluate()
        self.assertFalse(c.alerts)
        c.public.append(dict(row,rx_sign='PY3ABC'))
        c.evaluate()
        self.assertEqual(c.sequence,1)
        c.request(dict(op='ackAll',through=1))
        w.openings.evaluate(c,now+2000)
        self.assertFalse(next(iter(c.alerts.values()))['current'])
        for r in c.public:r['epoch']=now+3000
        w.openings.evaluate(c,now+3010)
        self.assertEqual(c.sequence,1)
        item=next(iter(c.alerts.values()))
        self.assertTrue(item['current'])
        self.assertFalse(item['unread'])
        for r in c.public:r['epoch']=now+11000
        w.openings.evaluate(c,now+11010)
        self.assertEqual(c.sequence,2)
        self.assertEqual(sum(r['unread'] for r in c.alerts.values()),1)

    def test_legacy_and_solar_rules(self):
        c=self.c
        legacy={k:v for k,v in w.DEFAULT.items() if k not in w.ALERT_DEFAULTS}
        legacy.update(alerts=True,regional=True,grid='DM14')
        with c.db:c.write('settings',legacy)
        c=w.Cache(self.path)
        self.addCleanup(c.db.close)
        self.assertTrue(c.cfg['alertRegional'] and c.cfg['alertF2'])
        c.save(dict(c.cfg,alertRegional=False,alertF2=False,alertXray=False))
        c.save(legacy)
        self.assertFalse(c.cfg['alertRegional'])
        self.assertTrue(c.enabled('regional'))
        now=int(time.time())
        c.feeds=dict(xray=dict(points=[[now,.00002]],epoch=now),model=dict(epoch=now,sectors=[[20]*13]*24))
        c.evaluate()
        self.assertFalse(c.alerts)
        c.save(dict(c.cfg,alertF2=True,alertBands=['20']))
        self.assertEqual(set(c.alerts),{'F220'})
        c.save(dict(c.cfg,alertXray=True))
        self.assertEqual(set(c.alerts),{'F220','solar'})

    def test_external_display(self):
        old=dict(w.DEFAULT)
        del old['external']
        with self.c.db:self.c.write('settings',old)
        c=w.Cache(self.path)
        self.addCleanup(c.db.close)
        self.assertEqual(c.request(dict(op='display')),dict(external='K4',delay=0))
        for mode in ('WorldView','K4'):
            c.request(dict(op='settings',settings=dict(old,external=mode)))
            c.save(old)
            self.assertEqual(c.read('settings',{})['external'],mode)
            self.assertEqual(c.request(dict(op='display')),dict(external=mode,delay=0))
        with self.assertRaises(ValueError):c.save(dict(old,external='Unknown'))

    def test_dormant_policy(self):
        c=self.c
        off=dict(w.DEFAULT,solar=False,grid='FN31')
        for prefs in (dict(solar=True),dict(regional=True),dict(alerts=True),dict(dormant=False),
                      dict(main='WSPR',idle=5),dict(main='WorldView',idle=1),
                      dict(external='WSPR'),dict(external='WorldView')):
            c.save(dict(off,**prefs))
            self.assertFalse(c.sleeping(),prefs)
        with self.assertRaises(ValueError):c.save(dict(off,dormant=1))
        legacy=off.copy()
        del legacy['dormant']
        c.save(dict(off,dormant=False))
        c.save(legacy)
        self.assertFalse(c.cfg['dormant'])
        with c.db:c.write('settings',legacy)
        restored=w.Cache(self.path)
        self.addCleanup(restored.db.close)
        self.assertTrue(restored.sleeping())
        self.assertTrue(restored.request(dict(op='poll'))['dormant'])

    def test_dormant_workers(self):
        async def exercise():
            c=self.c
            c.save(dict(w.DEFAULT,solar=False,band='Follow',hf=dict(w.hf.DEFAULT,watts=0)))
            with patch.object(c,'evaluate') as watch,patch.object(w,'cat_band',return_value='20') as band, \
                 patch.object(w.hf,'power',return_value=10) as power,patch.object(c.hf,'rotate') as rotate, \
                 patch.object(asyncio,'open_unix_connection',create=True,new_callable=AsyncMock,side_effect=OSError) as connect:
                jobs=[c.monitor(),c.watch(),c.follow(),c.hf.work(),c.hf.follow_power(),c.hf.maintain()]
                tasks=[asyncio.create_task(job) for job in jobs]
                try:
                    await asyncio.sleep(.03)
                    for check in (watch,band,power,rotate,connect):check.assert_not_called()
                    self.assertTrue(all(not job.done() for job in tasks))
                    c.panel(self,True)
                    for _ in range(50):
                        if all(x.called for x in (watch,band,power,rotate,connect)):break
                        await asyncio.sleep(.01)
                    for check in (watch,band,power,rotate,connect):check.assert_called_once()
                    c.panel(self,False)
                    self.assertTrue(c.sleeping())
                finally:
                    for t in tasks:t.cancel()
                    await asyncio.gather(*tasks,return_exceptions=True)
        asyncio.run(exercise())

    def test_dormant_panels_and_display_wake(self):
        c=self.c
        c.save(dict(w.DEFAULT,solar=False))
        class Panel:
            def __init__(self):
                self.reader=asyncio.StreamReader()
                self.replies=asyncio.Queue()
                self.task=asyncio.create_task(c.client(self.reader,self))
            def write(self,data):self.replies.put_nowait(json.loads(data))
            async def drain(self):pass
            def close(self):self.reader.feed_eof()
            async def send(self,**cmd):
                self.reader.feed_data((json.dumps(cmd)+'\n').encode())
                return await asyncio.wait_for(self.replies.get(),1)
        async def exercise():
            a,b=Panel(),Panel()
            frontend,hdmi=Panel(),Panel()
            for p,key in ((frontend,'main'),(hdmi,'external')):
                reply=await p.send(op='display',screen=key,watch=True)
                self.assertTrue(reply['parked'])
                self.assertEqual(reply[key],'K4')
            self.assertTrue((await a.send(op='poll'))['dormant'])
            self.assertFalse((await a.send(op='open'))['dormant'])
            self.assertFalse((await b.send(op='poll',visible=True))['dormant'])
            self.assertFalse((await a.send(op='close'))['dormant'])
            b.close()
            await asyncio.wait_for(b.task,1)
            self.assertTrue(c.sleeping())
            self.assertEqual(len(c.parked),2)
            self.assertFalse((await a.send(op='open'))['dormant'])
            answer=await a.send(op='settings',settings=dict(c.cfg,external='WSPR'))
            self.assertTrue(answer['settingsSaved'])
            await asyncio.wait_for(asyncio.gather(frontend.task,hdmi.task),1)
            self.assertFalse(c.parked)
            self.assertFalse((await a.send(op='close'))['dormant'])
            a.close()
            await asyncio.wait_for(a.task,1)
            self.assertFalse(c.panels)
        asyncio.run(exercise())

    def test_independent_displays(self):
        c=self.c
        c.station['history']=[['sample']]
        for main in ('K4','WSPR','WorldView'):
            for ext in ('K4','WSPR','WorldView'):
                c.save(dict(c.cfg,main=main,external=ext,idle=5,externalIdle=10))
                for screen,mode,delay in [('main',main,5),('external',ext,10)]:
                    data=c.request(dict(op='display',screen=screen))
                    self.assertEqual((data[screen],data['delay']),(mode,delay))
                    self.assertEqual('history' in data,mode=='WSPR')
        for change in (dict(main='Unknown'),dict(externalIdle=-1),dict(externalIdle=121),dict(main='WSPR',idle=0)):
            with self.assertRaises(ValueError):c.save(dict(c.cfg,**change))
        for ext,main in [('K4','WorldView'),('WorldView','K4'),('WSPR','K4')]:
            old=dict(c.cfg,external=ext,idle=5)
            del old['main'],old['externalIdle']
            with c.db:c.write('settings',old)
            migrated=w.Cache(self.path)
            self.addCleanup(migrated.db.close)
            self.assertEqual((migrated.cfg['main'],migrated.cfg['externalIdle'],migrated.cfg['idle']),(main,0,5))

    def test_idle_map_layouts(self):
        old=dict(w.DEFAULT,main='WorldView',idle=5,external='WorldView')
        del old['mainFull'],old['externalFull']
        with self.c.db:self.c.write('settings',old)
        c=w.Cache(self.path)
        self.addCleanup(c.db.close)
        self.assertFalse(c.cfg['mainFull'] or c.cfg['externalFull'])
        for main in (True,False):
            for external in (False,True):
                c.save(dict(old,mainFull=main,externalFull=external))
                c.save(old)
                self.assertEqual(c.request(dict(op='display',screen='main'))['full'],main)
                self.assertEqual(c.snapshot(-1)['settings']['externalFull'],external)
        for key in ('mainFull','externalFull'):
            with self.assertRaises(ValueError):c.save(dict(c.cfg,**{key:1}))

    def test_display_grid(self):
        with self.c.db:self.c.write('settings',dict(w.DEFAULT,external='DXCluster'))
        c=w.Cache(self.path)
        self.addCleanup(c.db.close)
        row=['','1420',-17,0.2,14.097116,0,'JA1ABC','PM95',30]
        c.station.update(config=dict(grid='FN42'),history=[row],monitoring=True,band='20')
        data=c.request(dict(op='display'))
        self.assertEqual(data['external'],'WSPR')
        self.assertEqual(data['history'],[row])
        self.assertEqual(data['grid'],'FN42')
        c.station.update(history=[])
        self.assertEqual(c.request(dict(op='display'))['history'],[])
        c.save(dict(c.cfg,external='WSPR'))
        self.assertEqual(c.read('settings',{})['external'],'WSPR')
        with self.assertRaises(ValueError):c.save(dict(c.cfg,external='DXCluster'))

    def test_settings(self):
        for change in (dict(band='90'),dict(grid='ZZ99'),dict(idle=-1),dict(armed=True),
                       dict(alertRepeat=-1),dict(alertPairs=1),dict(alertRegions=['Mars']),dict(alertBands=['99'])):
            with self.assertRaises(ValueError):w.validate(dict(w.DEFAULT,**change))
