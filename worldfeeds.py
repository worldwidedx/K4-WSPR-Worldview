"""WorldView public observations. All coordinates are east-positive."""
import datetime as dt
import email.utils
import json
import math
import re
import time
import urllib.parse
import urllib.request
from pathlib import Path
from collections import defaultdict
from reports import grid_center, nearest_muf
from wspr import DIALS

NOAA='https://services.swpc.noaa.gov/'
KC='https://prop.kc2g.com/'
GRID=re.compile('[A-R]{2}[0-9]{2}([A-X]{2})?')
CALL=re.compile('[A-Za-z0-9/-]{1,20}')
def get(url):
    req=urllib.request.Request(url,headers={'User-Agent':'K4-WorldView/1.0'})
    with urllib.request.urlopen(req,timeout=12) as r:
        data=r.read(3000001)
        if len(data)>3000000:raise ValueError('oversize response')
        return data,r.headers

def stamp(s):
    return int(dt.datetime.fromisoformat(s.rstrip('Z')).replace(tzinfo=dt.timezone.utc).timestamp())

def rows(path):
    data=json.loads(get(NOAA+path)[0])
    if isinstance(data[0],list):
        return [dict(zip(data[0],r)) for r in data[1:]]
    return data

def solar():
    flux=rows('json/f107_cm_flux.json')
    sfi=sorted([stamp(r['time_tag']),round(float(r['flux']))] for r in flux
               if r['flux'] and 0<float(r['flux'])<500 and stamp(r['time_tag'])>time.time()-604800)
    kp=rows('products/noaa-planetary-k-index.json')
    geom=sorted([stamp(r['time_tag']),float(r['Kp']),int(r['a_running'])] for r in kp
                if r.get('Kp') is not None and r.get('a_running') is not None)
    forecast=rows('products/noaa-planetary-k-index-forecast.json')
    future=sorted([stamp(r['time_tag']),float(r['kp'])] for r in forecast if r.get('kp') is not None and stamp(r['time_tag'])>time.time())
    return dict(epoch=geom[-1][0],sfi=sfi,kp=geom,forecast=future)

def xray():
    points=sorted([stamp(r['time_tag']),float(r['flux'])] for r in rows('json/goes/primary/xrays-6-hour.json')
                  if r['energy']=='0.1-0.8nm' and r.get('flux') and float(r['flux'])>0)
    return dict(epoch=points[-1][0],points=points[-360:])

def drap():
    raw=get(NOAA+'text/drap_global_frequencies.txt')[0].decode()
    when=stamp(re.search(r'Valid At\s*:\s*(\d{4}-\d\d-\d\d \d\d:\d\d)',raw)[1])
    cells=[]
    for line in raw.splitlines():
        if '|' in line:
            lat,data=line.split('|')
            if int(lat)!=89-2*len(cells):raise ValueError('latitude')
            cells.append([round(float(v)*10) for v in data.split()])
    if len(cells)!=90 or any(len(row)!=90 for row in cells):raise ValueError('grid')
    return dict(epoch=when,cells=cells)

def aurora():
    data=json.loads(get(NOAA+'json/ovation_aurora_latest.json')[0])
    cells=[[0]*180 for _ in range(90)]
    for x,y,v in data['coordinates']:
        i=min(89,int((90-y)//2))
        j=int((180+x)%360//2)
        cells[i][j]=max(cells[i][j],int(v))
    return dict(epoch=stamp(data['Observation Time']),forecast=stamp(data['Forecast Time']),cells=cells)

def nearby(grid):
    lat,lon=grid_center(grid[:4])
    result=[]
    for y in range(int(lat+90)-2,int(lat+90)+3):
        if not 0<=y<180:continue
        for d in range(-2,3):
            x=(int((lon+180)/2)+d)%180
            result.append(chr(65+x//10)+chr(65+y//10)+str(x%10)+str(y%10))
    return result

def regional(grid,previous=None):
    # Request only public grid cells. No operator callsign, credentials or exact QTH.
    if not GRID.fullmatch(grid):raise ValueError('grid')
    area=nearby(grid)
    cells=','.join("'%s'"%s for s in area)
    local=set(area)
    q=("SELECT toUnixTimestamp(time) AS epoch, tx_sign, tx_loc, rx_sign, rx_loc, frequency AS freq, snr "
       "FROM wspr.rx WHERE time >= now() - INTERVAL 15 MINUTE AND "
       "(substring(tx_loc,1,4) IN (%s) OR substring(rx_loc,1,4) IN (%s)) "
       "ORDER BY time DESC LIMIT 1800 FORMAT JSONEachRow"%(cells,cells))
    raw=get('https://db1.wspr.live/?'+urllib.parse.urlencode(dict(query=q)))[0]
    # The 15-minute query overlaps two earlier polls. Only skip byte-for-byte
    # matches from the last committed batch. A corrected report is still new.
    lines=raw.splitlines()
    overlaps={}
    if previous:
        overlaps={line:previous[line] for line in lines if line in previous}
        lines=[line for line in lines if line not in overlaps]
    result=[]
    # Decode JSONEachRow in one pass, using one grid lookup for the whole reply.
    reports=json.loads(b'['+b','.join(lines)+b']')
    if len(reports)!=len(lines):raise ValueError('expected one report per line')
    for line,r in zip(lines,reports):
        tx=r['tx_loc'].upper()
        if not GRID.fullmatch(tx) or not GRID.fullmatch(r['rx_loc'].upper()):continue
        if not CALL.fullmatch(r['tx_sign']) or not CALL.fullmatch(r['rx_sign']):continue
        for k in ('freq','epoch','snr'):r[k]=int(r[k])
        r['nearTx']=tx[:4] in local
        r['public']=True
        result.append(r)
        if previous is not None:overlaps[line]=r['epoch']
    feed=dict(epoch=int(time.time()),spots=result)
    if previous is not None:feed['_lines']=overlaps
    return feed

def sensors(grid):
    raw=json.loads(get(KC+'api/stations.json')[0])
    now=int(time.time())
    data=nearest_muf(raw,grid or 'JJ00',now)
    if not grid:
        data={'sites':[dict(s,km=-1) for s in data.get('sites',[])]}
    return dict(data,fetched=now)

def destination(lat,lon,angle,km):
    a,b,d=map(math.radians,(lat,angle,km/111.195))
    y=math.asin(max(-1,min(1,math.sin(a)*math.cos(d)+math.cos(a)*math.sin(d)*math.cos(b))))
    x=math.atan2(math.sin(b)*math.sin(d)*math.cos(a),math.cos(d)-math.sin(a)*math.sin(y))
    return math.degrees(y),(lon+math.degrees(x)+180)%360-180

def contours(field):
    raw,h=get(KC+'renders/current/'+field+'-normal-now.geojson')
    when=int(email.utils.parsedate_to_datetime(h['Last-Modified']).timestamp())
    # Sample the supplied isolines on their native degree grid.
    levels={}
    for f in json.loads(raw)['features']:
        if f['geometry']['type']!='LineString':continue
        level=float(f['properties']['level-value'])
        levels.setdefault(level,[]).extend(f['geometry']['coordinates'])
    if not levels:raise ValueError('empty contours')
    return when,levels

def interpolate(levels,lat,lon):
    c=math.cos(math.radians(lat))
    distances=[]
    for level,points in levels.items():
        d=min((((x-lon+180)%360-180)*c)**2+(y-lat)**2 for x,y in points)
        if d<=900:distances.append((math.sqrt(d),level))
    distances.sort()
    if not distances or distances[0][0]>15:return 0
    d,a=distances[0]
    if len(distances)==1 or d==0:return a
    e,b=distances[1]
    return (e*a+d*b)/(d+e)

def limit(critical,muf,km):
    if not critical or muf<=critical:return 0
    a=1500/6371
    r=math.cos(a)+math.sin(a)/math.sqrt((muf/critical)**2-1)
    if not 1/math.cos(a)<=r<=1.15:return 0
    b=km/12742
    return round(critical*math.hypot(1,math.sin(b)/(r-math.cos(b))),2)

def spatial(levels):
    """Index contour vertices to keep worldwide sampling off the UI thread."""
    tiles=defaultdict(list)
    for level,points in levels.items():
        for x,y in points:
            tiles[int((x+180)//10)%36,int((y+90)//10)].append((x,y,level))
    def sample(lat,lon):
        c=math.cos(math.radians(lat))
        i,j=int((lon+180)//10),int((lat+90)//10)
        span=min(18,math.ceil(3/max(.01,c)))
        nearest={}
        for x in (range(36) if span==18 else [(i+k)%36 for k in range(-span,span+1)]):
            for y in range(j-3,j+4):
                for a,b,v in tiles.get((x,y),()):
                    d=((a-lon+180)%360-180)**2*c*c+(b-lat)**2
                    if d<=900 and d<nearest.get(v,901):nearest[v]=d
        pair=sorted((math.sqrt(d),v) for v,d in nearest.items())[:2]
        if not pair or pair[0][0]>15:return 0
        d,a=pair[0]
        if len(pair)==1 or d==0:return a
        e,b=pair[1]
        return (e*a+d*b)/(d+e)
    return sample

def multihop(lat,lon,targets,at):
    """Short great circle, equal F2 hops; the weakest midpoint limits the route."""
    routes=[]
    a=math.radians(lat)
    for name,x,y,*_ in targets:
        b,d=math.radians(y),math.radians(x-lon)
        km=6371*math.acos(max(-1,min(1,math.sin(a)*math.sin(b)+math.cos(a)*math.cos(b)*math.cos(d))))
        if km<250 or km>20014:continue
        az=math.degrees(math.atan2(math.sin(d)*math.cos(b),
            math.cos(a)*math.sin(b)-math.sin(a)*math.cos(b)*math.cos(d)))%360
        count=math.ceil(km/3000)
        hop=km/count
        ceilings=[limit(*at(*destination(lat,lon,az,(i+.5)*hop)),hop) for i in range(count)]
        if min(ceilings)>0:
            routes.append([round(x,3),round(y,3),round(km),count,min(ceilings),round(az,2),name])
    return routes

def route_weather(grid,routes,feeds,now):
    """Sample D-region crossings on both legs, and auroral exposure along the arc."""
    if not grid or not routes:return []
    lat,lon=grid_center(grid)
    def sample(key,n):
        cells=feeds.get(key,{}).get('cells',[])
        if len(cells)!=90 or any(len(row)!=n for row in cells):return lambda a,b:-1
        return lambda a,b:cells[min(89,int((90-a)/2))][int((b+180)%360*n/360)%n]
    drap,aurora=sample('drap',90),sample('aurora',180)
    dec=.4091*math.sin(2*math.pi*(time.gmtime(now).tm_yday-81)/365.24)
    noon=180-now%86400/240
    result=[]
    for row in routes:
        x,y,km,count,ceiling,az,name=row
        absorption=oval=-1
        polar=lit=0
        # Approximate 90 km crossing of each leg using a 300 km F2 shell.
        theta=km/count/12742
        vx,vy=6671*math.cos(theta)-6371,6671*math.sin(theta)
        norm=vx*vx+vy*vy
        frac=(math.sqrt((6371*vx)**2+norm*(6461**2-6371**2))-6371*vx)/norm
        cross=6371*math.atan2(frac*vy,6371+frac*vx)
        for i in range(count):
            for distance in (i*km/count+cross,(i+1)*km/count-cross):
                p,q=destination(lat,lon,az,distance)
                absorption=max(absorption,drap(p,q))
                r=math.radians(p)
                lit+=math.sin(r)*math.sin(dec)+math.cos(r)*math.cos(dec)*math.cos(math.radians(q-noon))>0
        for i in range(count*6+1):
            p,q=destination(lat,lon,az,km*i/(count*6))
            oval=max(oval,aurora(p,q))
            polar=max(polar,abs(p))
        result.append(row+[absorption,oval,round(polar),round(lit/(2*count),2)])
    return result

def model(grid):
    lat,lon=grid_center(grid)
    t,m=contours('mufd')
    u,f=contours('fof2')
    if abs(t-u)>900 or not 0<=time.time()-min(t,u)<3600:raise ValueError('stale contours')
    values={}
    critical_at,muf_at=spatial(f),spatial(m)
    def at(a,b):
        k=round(a),round(b)
        if k not in values:values[k]=critical_at(*k),muf_at(*k)
        return values[k]
    critical,muf=at(lat,lon)
    # Each cell is a single-hop MUF estimate at the path midpoint.
    sectors=[[limit(*at(*destination(lat,lon,az,d/2)),d) for d in range(0,3001,250)]
             for az in range(0,360,15)]
    targets=json.loads(Path(__file__).with_name('countries.json').read_text())
    return dict(epoch=min(t,u),fof2=round(critical,2),mufd=round(muf,2),sectors=sectors,
                routes=multihop(lat,lon,targets,at))

def band(freq):
    return next((b for b,d in DIALS.items() if 1250<=freq-d<=1750),None)

# A sector must span the full 0–3000 km scan to count toward a band
# prediction. Keep missing sectors out of both sides of a trend comparison.
MIN_BEARINGS=18
MIN_FAVORABLE=12

def coverage_masks(model):
    sectors=model.get('sectors',[])
    limits={i:max(row) for i,row in enumerate(sectors)
            if len(sectors)==24 and len(row)==13 and min(row)>0}
    known=sum(1<<i for i in limits)
    return known,{b:sum(1<<i for i,v in limits.items() if v>=(dial+1500)/1e6)
                  for b,dial in DIALS.items() if b!='6'}

def bearings(mask):
    return bin(mask).count('1')  # Python 3.7 on the radio
