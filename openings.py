"""Geographic alert grouping and immutable trigger evidence for WorldView."""
from collections import defaultdict
from functools import lru_cache
import json
import math
from pathlib import Path
import zlib
import worldfeeds as f

ALERT_REGIONS=(
    'Western US','Central US','Eastern US','Alaska',
    'Western Canada','Central Canada','Eastern Canada','Greenland',
    'Central America','Caribbean','South America','Hawaii',
    'Western Europe','Northern Europe','Southern Europe','Eastern Europe',
    'Western Asia','Central Asia','Southern Asia','Russia',
    'Eastern Asia','South-Eastern Asia','Japan & Korea','Melanesia',
    'Northern Africa','Western Africa','Middle Africa','Eastern Africa',
    'Southern Africa','Australia','New Zealand','Antarctica','Unknown region')


@lru_cache(maxsize=1)
def polygons():
    indexed=defaultdict(list)
    for name,_,_,_,parts,region in json.loads(Path(__file__).with_name('countries.json').read_text()):
        for poly in parts:
            xs,ys=zip(*poly)
            for y in range(math.floor(min(ys)/10),math.floor(max(ys)/10)+1):
                indexed[y].append((min(xs),max(xs),poly,name,region))
    return indexed


@lru_cache(maxsize=8192)
def region_for(loc):
    # Use the reported grid center rather than callsign country.
    y,x=f.grid_center(loc)
    for lo,hi,poly,name,region in polygons()[math.floor(y/10)]:
        if not lo<=x<=hi:continue
        inside=False
        a,b=poly[-1]
        for c,d in poly:
            if (b>y)!=(d>y) and x<(a-c)*(y-d)/(b-d)+c:inside=not inside
            a,b=c,d
        if not inside:continue
        if name in ('South Korea','Japan','North Korea'):return 'Japan & Korea'
        if name in ('Australia','New Zealand','Greenland','Russia'):return name
        if name in ('Canada','United States of America'):
            if y>52 and (x<-130 or x>160) and name.startswith('United'):return 'Alaska'
            if y<25 and x<-145:return 'Hawaii'
            return ('Western' if x<-105 else 'Central' if x<-88 else 'Eastern')+(' Canada' if name=='Canada' else ' US')
        if region=='Seven seas (open ocean)':return ''
        return region
    return ''


def bearing(grid,loc):
    a,x=map(math.radians,f.grid_center(grid))
    z,y=map(math.radians,f.grid_center(loc))
    angle=math.atan2(math.sin(y-x)*math.cos(z),math.cos(a)*math.sin(z)-math.sin(a)*math.cos(z)*math.cos(y-x))
    return ('N','NE','E','SE','S','SW','W','NW')[round(angle*4/math.pi)%8]


def groups(cache,now,include_hf=True):
    if include_hf and hasattr(cache,'hf'):
        import propagation
        yield from propagation.signals(cache,now)
    prefs=cache.cfg
    cfg=cache.station.get('config',{})
    call=cfg.get('call','')
    for source,rows in [('Verified here',cache.station.get('paths',[])),('Regional',cache.public)]:
        nearby=source=='Regional'
        if not cache.grid or (nearby and not (prefs['regional'] and prefs['alertRegional'])):continue
        if not nearby and (not call or cfg.get('grid','')[:4]!=cache.grid[:4]):continue
        hits=defaultdict(list)
        for r in rows:
            if not 0<=now-int(r.get('epoch',0))<1800:continue
            involved=call and call in (r['tx_sign'],r['rx_sign'])
            if nearby and involved or not nearby and not involved:continue
            b=f.band(int(r['freq']))
            tx=r['nearTx'] if nearby else r['tx_sign']==call
            if not nearby and not prefs['alertTx' if tx else 'alertRx']:continue
            loc=r['rx_loc' if tx else 'tx_loc'].upper()
            if b not in prefs['alertBands'] or not f.GRID.fullmatch(loc):continue
            area=region_for(loc)
            if (area or 'Unknown region') not in prefs['alertRegions']:continue
            area=area or 'Bearing '+bearing(cache.grid,loc)
            hits[b,area].append(r)
        for (b,area),items in hits.items():
            items.sort(key=lambda v:int(v['epoch']),reverse=True)
            r=items[0]
            key='|'.join((source,b,area))
            previous=cache.alerts.get(key,{})
            if nearby and not previous.get('current'):
                pairs={(v['tx_sign'],v['rx_sign']) for v in items}
                if len(pairs)<prefs['alertPairs']:continue
            tx=r['nearTx'] if nearby else r['tx_sign']==call
            loc=r['rx_loc' if tx else 'tx_loc'].upper()
            recent=sum(now-int(v['epoch'])<900 for v in items)
            fading=not recent or recent*2<=len(items)-recent
            yield key,dict(band=b,source=source,region=area,direction=bearing(cache.grid,loc),
                           last=int(r['epoch']),status='Fading' if fading else 'Active'),items
    model={k:v for k,v in cache.feeds.get('model',{}).items() if k!='routes'}
    if prefs['alertF2'] and prefs['solar'] and 0<=now-model.get('epoch',0)<3600:
        known,masks=f.coverage_masks(model)
        if f.bearings(known)>=f.MIN_BEARINGS:
            for b,mask in masks.items():
                if b in prefs['alertBands'] and f.bearings(mask)>=f.MIN_FAVORABLE:
                    yield 'F2'+b,dict(band=b,source='Predicted F2',region='F2 coverage',direction='',
                                      last=model['epoch'],status='Predicted'),[]
    x=cache.feeds.get('xray',{})
    if prefs['alertXray'] and prefs['solar'] and 0<=now-x.get('epoch',0)<1800 and x.get('points') and x['points'][-1][1]>=1e-5:
        yield 'solar',dict(band='',source='Elevated X-rays',region='Solar activity',direction='',
                           last=x['epoch'],status='Active'),[]


def evidence(cache,ident):
    row=cache.db.execute('SELECT payload FROM evidence WHERE id=?',(ident,)).fetchone()
    return json.loads(zlib.decompress(row[0])) if row else {}


def save(cache,item,items,now):
    ident=item['id']
    data=evidence(cache,ident)
    if not data:
        data=dict(grid=cache.grid,call=cache.station.get('config',{}).get('call',''),trigger=items)
        rows=cache.public if item['source']=='Regional' else cache.station.get('paths',[])
        if items:
            data['context']=[r for r in rows if 0<=now-int(r['epoch'])<1800 and f.band(int(r['freq']))==item['band']
                             and r not in items]
        if item['source']=='Elevated X-rays':
            data['xray']=cache.feeds.get('xray',{})
            data['drap']=cache.feeds.get('drap',{})
    if items:
        # Keep the complete trigger window and latest window, even on an
        # opening lasting days. Preserve one report per intervening path.
        paths={}
        for r in items+data.get('paths',[]):
            paths.setdefault((r['tx_sign'],r['rx_sign'],r['tx_loc'],r['rx_loc']),r)
        data['paths']=list(paths.values())[:1500]
        data['latest']=items
    model={k:v for k,v in cache.feeds.get('model',{}).items() if k!='routes'}
    if cache.cfg['solar'] and 0<=now-model.get('epoch',0)<3600:
        data.setdefault('triggerModel',model)
        data['model']=model
    cache.db.execute('INSERT OR REPLACE INTO evidence VALUES(?,?)',
                     (ident,zlib.compress(json.dumps(data,separators=(',',':')).encode(),2)))


def detail(cache,ident):
    item=next((r for r in cache.alerts.values() if r['id']==ident),None)
    if not item:return {'id':ident,'missing':True}
    data=evidence(cache,ident)
    unique={}
    for group in ('latest','trigger','paths'):
        for r in data.pop(group,[]):
            unique.setdefault((r['epoch'],r['tx_sign'],r['rx_sign'],r['freq']),r)
    data['reports']=sorted(unique.values(),key=lambda v:int(v['epoch']),reverse=True)
    return dict(item,**data)


def evaluate(cache,now):
    live=list(groups(cache,now))
    paths=[dict(r,area=fields['region']) for _,fields,items in live if fields['status']=='Active'
           for r in items[:12] if 0<=now-int(r['epoch'])<900][:300]
    if paths!=cache.openPaths:
        cache.openPaths=paths
        cache.version+=1
    pending=live if cache.cfg['alerts'] else []
    changed=False
    keys={k for k,_,_ in pending}
    with cache.db:
        # Reuse an old band alert only if its timestamp and direction
        # identify the same retained group. Do not invent missing evidence.
        for key,fields,items in pending:
            legacy=fields['source']+fields['band']
            prior=cache.alerts.get(legacy)
            if prior and items and key not in cache.alerts and prior['current']:
                match=False
                for r in items:
                    if int(r['epoch'])!=prior['last']:continue
                    tx=r.get('nearTx',r['tx_sign']==cache.station.get('config',{}).get('call'))
                    loc=r['rx_loc' if tx else 'tx_loc'].upper()
                    if bearing(cache.grid,loc)==prior['direction']:match=True;break
                if match:
                    prior.update(first=min(int(r['epoch']) for r in items),status=fields['status'],recovered=True)
                    cache.alerts[key]=cache.alerts.pop(legacy)
            elif not items and key in cache.alerts:
                old=cache.alerts[key]
                if 'status' not in old and old['current'] and fields['last']>=old['last']:
                    old.update(status=fields['status'],recovered=True,first=fields['last'])
        for key,row in list(cache.alerts.items()):
            if key not in keys and row['current']:
                row.update(current=False,status='Historical')
                changed=True
            if not row['current'] and not row['unread'] and now-row['last']>604800:
                del cache.alerts[key]
                cache.db.execute('DELETE FROM evidence WHERE id=?',(row['id'],))
                changed=True
        for key,fields,items in pending:
            old=cache.alerts.get(key,{})
            # Reuse the same alert and read flag across short regional gaps.
            if key.startswith('HF|') and old and old['current'] and old['last']>fields['last']:
                fields['last']=old['last']
            merge=(old and key.startswith('HF|') and (old['current'] or fields['last']-old['last']<max(1,cache.cfg['alertRepeat'])*3600)) or (old and fields['source']=='Regional' and cache.cfg['alertRepeat']>0
                   and fields['last']-old['last']<3600*cache.cfg['alertRepeat'])
            if old and not merge and (not old['current'] or fields['last']-old['last']>=(3600 if key.startswith('F2') else 1800)):
                old.update(current=False,status='Historical')
                cache.alerts['archive'+str(old['id'])]=old
                old={}
            # The old build only kept timestamps. Preserve legacy entries
            # separately rather than attributing new paths to those alerts.
            if old and 'status' not in old:
                old.update(current=False,status='Historical')
                cache.alerts['legacy'+str(old['id'])]=old
                old={}
            if not old:
                cache.sequence+=1
                old=dict(id=cache.sequence,unread=True,first=min((int(r['epoch']) for r in items),default=fields['last']))
            if old.get('last',0)>fields['last']:continue
            marker=(len(items),fields['last'])
            if key.startswith('HF|'):marker+=(fields['forecast'],fields['rel'])
            if old.get('current') and old.get('marker')==list(marker) and old.get('status')==fields['status']:continue
            row=dict(old,current=True,marker=list(marker),**fields)
            if old.get('marker')!=row['marker']:save(cache,row,items,now)
            cache.alerts[key]=row
            changed=True
        if changed:cache.persist_alerts()
