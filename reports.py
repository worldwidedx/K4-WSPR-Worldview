"""WSPRnet and PSK Reporter transport. Only locally decoded spots enter upload()."""
import datetime
import email.utils
import json
import math
import random
import re
import socket
import struct
import time
import urllib.parse
import urllib.request

DOMAIN = random.getrandbits(32)


def packet(spot, sequence):
    # Same enterprise templates and field order as WSJT-X PSKReporterIPFIX.cpp.
    def group(number, data):
        data += bytes(-len(data) % 4)
        return struct.pack('!HH', number, 4+len(data)) + data

    def fields(items):
        return b''.join(struct.pack('!HHI', 32768+n, length, 30351) for n, length in items)

    def string(value):
        value = value.encode('ascii')
        return bytes([len(value)]) + value

    var = 65535
    body = group(2, struct.pack('!HH', 0x50e3, 7) +
                 fields([(1,var),(5,5),(6,1),(10,var),(3,var),(11,1)]) +
                 struct.pack('!HH',150,4))
    body += group(3, struct.pack('!HHH',0x50e2,5,1) +
                  fields([(i,var) for i in (2,4,8,9,13)]))
    body += group(0x50e2, b''.join(map(string, (spot['rx_sign'],spot['rx_loc'],
                                               'K4 WSPR 0.1','','Elecraft K4'))))
    body += group(0x50e3, string(spot['tx_sign']) + spot['freq'].to_bytes(5,'big') +
                  struct.pack('!b',spot['snr']) + string('WSPR') + string(spot['tx_loc']) +
                  struct.pack('!BI',1,spot['epoch']))
    return struct.pack('!HHIII',10,len(body)+16,int(time.time()),sequence,DOMAIN)+body


def upload(destination,s,sequence):
    if destination=='psk':
        with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as sock:
            sock.settimeout(5)
            sock.sendto(packet(s,sequence),('report.pskreporter.info',4739))
        return 'sent'
    when=datetime.datetime.utcfromtimestamp(s['epoch'])
    fields=dict(function='wspr',date=when.strftime('%y%m%d'),time=when.strftime('%H%M'),
                rcall=s['rx_sign'],rgrid=s['rx_loc'],rqrg='%.6f'%(s['dial']/1e6),
                tcall=s['tx_sign'],tgrid=s['tx_loc'],tqrg='%.6f'%(s['freq']/1e6),
                sig=s['snr'],dt=s['dt'],drift=s['drift'],dbm=s['power'],mode=2,version='K4WSPR')
    data=urllib.parse.urlencode(fields).encode('ascii')
    with urllib.request.urlopen('https://wsprnet.org/post/',data,timeout=10) as r:
        page=r.read(8192).lower()
        if not re.search(rb'\b[1-9][0-9]*\s+spot\(s\) added',page):
            raise ValueError('WSPRnet response unconfirmed')
    return 'ok'


def heard(call,grid):
    if not re.fullmatch('[A-Z0-9]{3,6}',call):
        raise ValueError('Invalid station')
    query=("SELECT toUnixTimestamp(time) AS epoch, tx_sign, tx_loc, rx_sign, rx_loc, frequency AS freq, snr "
           "FROM wspr.rx WHERE time >= now() - INTERVAL 24 HOUR AND tx_sign = '%s' "
           "ORDER BY time DESC LIMIT 500 FORMAT JSONEachRow" % call)
    url='https://db1.wspr.live/?'+urllib.parse.urlencode(dict(query=query))
    with urllib.request.urlopen(url,timeout=12) as r:
        rows=[json.loads(line) for line in r.read(512000).splitlines()]
    return [s for s in rows if s['tx_sign']==call and s['tx_loc'][:4].upper()==grid[:4]
            and re.fullmatch('[A-Za-z0-9/-]{1,20}',s['rx_sign'])]


def solar():
    import xml.etree.ElementTree as ET
    with urllib.request.urlopen('https://www.hamqsl.com/solarxml.php',timeout=10) as r:
        data=ET.fromstring(r.read(65536))
    return [data.findtext('.//'+name,'–').strip()[:5] for name in ('solarflux','aindex','kindex')]


def grid_center(grid):
    lat=(ord(grid[1])-65)*10+int(grid[3])-90
    lon=(ord(grid[0])-65)*20+int(grid[2])*2-180
    if len(grid)==6:
        return lat+(ord(grid[5])-65+.5)/24,lon+(ord(grid[4])-65+.5)/12
    return lat+.5,lon+1


def nearest_muf(data,grid,now):
    """Nearest recent MUF(3000) observation. Station longitude is east-positive."""
    if not re.fullmatch('[A-R]{2}[0-9]{2}([A-X]{2})?',grid):
        return {}
    lat,lon=map(math.radians,grid_center(grid))
    sites={}
    for item in data:
        try:
            station=item['station']
            code=station['code']
            if not re.fullmatch('[A-Z0-9]{3,8}',code):continue
            when=datetime.datetime.fromisoformat(item['time'].rstrip('Z'))
            epoch=int(when.replace(tzinfo=datetime.timezone.utc).timestamp())
            mhz=float(item['mufd'])
            if not (0<=now-epoch<=3600 and 1<=mhz<=100):continue
            other=math.radians(float(station['latitude']))
            longitude=float(station['longitude'])
            if not -180<=longitude<=360:continue
            delta=math.radians(longitude)-lon
            cosd=math.sin(lat)*math.sin(other)+math.cos(lat)*math.cos(other)*math.cos(delta)
            km=round(6371*math.acos(min(1,max(-1,cosd))))
            if epoch>sites.get(code,{}).get('epoch',0) and abs(other)<=math.pi/2:
                sites[code]=dict(code=code,km=km,mhz=round(mhz,1),epoch=epoch,
                                 lat=math.degrees(other),lon=(longitude+180)%360-180,
                                 name=str(station.get('name') or code)[:80])
        except (KeyError,ValueError,TypeError,AttributeError,OverflowError):
            continue
    ordered=sorted(sites.values(),key=lambda r:r['km'])
    return dict(ordered[0],sites=ordered) if ordered else {}


def contour_value(features,lat,lon):
    # Interpolate between nearby contour lines, wrapping at the date line.
    closest={}
    scale=math.cos(math.radians(lat))
    for f in features:
        if f['geometry']['type']!='LineString':continue
        level=float(f['properties']['level-value'])
        prev=None
        for x,y in f['geometry']['coordinates']:
            px,py=((x-lon+180)%360-180)*scale,y-lat
            if prev and abs(px-prev[0])<5:
                dx,dy=prev[0]-px,prev[1]-py
                t=max(0,min(1,-(px*dx+py*dy)/(dx*dx+dy*dy or 1)))
                d=math.hypot(px+t*dx,py+t*dy)
                if d<closest.get(level,30):closest[level]=d
            prev=px,py
    pairs=sorted((d,level) for level,d in closest.items())
    if not pairs or pairs[0][0]>15:raise ValueError('Sparse contours')
    if len(pairs)==1:return pairs[0][1]
    (d,a),(e,b)=pairs[:2]
    return round((e*a+d*b)/(d+e or 1),2)


def regional_model(grid):
    lat,lon=grid_center(grid)
    times=[]
    result={}
    for field in ('mufd','fof2'):
        url='https://prop.kc2g.com/renders/current/'+field+'-normal-now.geojson'
        with urllib.request.urlopen(url,timeout=10) as r:
            times.append(int(email.utils.parsedate_to_datetime(r.headers['Last-Modified']).timestamp()))
            result[field]=contour_value(json.loads(r.read(1500000))['features'],lat,lon)
    if max(times)-min(times)>900 or not 0<=time.time()-min(times)<3600:
        raise ValueError('Stale contours')
    return dict(result,epoch=min(times))


def muf(grid):
    if not re.fullmatch('[A-R]{2}[0-9]{2}([A-X]{2})?',grid):return {}
    with urllib.request.urlopen('https://prop.kc2g.com/api/stations.json',timeout=10) as r:
        result=nearest_muf(json.loads(r.read(512000)),grid,time.time())
    try:
        result['model']=regional_model(grid)
    except (OSError,ValueError,KeyError,TypeError,AttributeError):
        pass  # Still display station measurements if the model is unavailable.
    return result
