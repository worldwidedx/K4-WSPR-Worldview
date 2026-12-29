"""Reference check and low-priority throughput test for the target."""
import ctypes as c
import os, time, resource
from pathlib import Path

def check(folder):
    lib=c.CDLL(str(folder/'libhf.so'))
    assert lib.start(os.fsencode(str(folder)+'/'))==0
    lib.setup.argtypes=[c.c_int]*6+[c.c_double]*7
    def run(pts,args):
        assert lib.setup(*args)==0
        buf=(c.c_float*(len(pts)//2*7))()
        assert lib.predict(len(pts)//2,pts,buf)==0
        return buf
    args=[1984,8,20,37,2,0,49.666667,6.316667,1000,0,6.1,1000,10]
    pts=(c.c_double*2)(51.116667,7.266667)
    row=run(pts,args)
    print('ITU 1-8-84 20 UTC',row[:],flush=True)
    assert abs(row[2]-30+87.05)<.04 and abs(row[5]-50.87)<.04 and abs(row[6]-52.19)<.04
    if (folder/'ionos05.bin').exists():
        args[:4]=[1985,5,20,18]
        b=run(pts,args)
        assert abs(b[5]-49.90)<.04 and abs(b[6]-51.31)<.04
    args=[2026,8,8,70,1,0,34.5,-117,100,35,14.1,2400,10]
    run(pts,args)
    args[8]=10
    low=run(pts,args)
    args[8]=100
    high=run(pts,args)
    assert abs(high[2]-low[2]-10)<.01 and abs(high[1]-low[1]-10)<.01
    for arc in (0,1):
        args[5]=arc
        start=time.monotonic()
        count=0
        for lat in range(89,-90,-2):
            pts=(c.c_double*360)(*(p for x in range(-179,180,2) for p in (lat,x)))
            b=run(pts,args)
            count+=sum(1 for i in b[::7] if i>=0)
        print('arc',arc,'valid',count,'of 16200',round(time.monotonic()-start,3),'s',resource.getrusage(resource.RUSAGE_SELF).ru_maxrss,'KiB',flush=True)
if __name__=='__main__':check(Path(__file__).resolve().parent)
