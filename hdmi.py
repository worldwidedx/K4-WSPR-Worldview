"""Temporary native HDMI mode for the K4 PAN process."""
import re
import subprocess
import sys

def layout(text):
    # Only the K4 extended desktop, never a mirrored, rotated or disabled output.
    rows=text.splitlines()
    screens={}
    modes=[]
    current=None
    output=None
    for line in rows:
        if not line.startswith(' '):
            output=None
            m=re.match(r'([\w-]+) connected (?:primary )?(\d+)x(\d+)\+(\d+)\+(\d+) \(',line)
            if m:
                output=m[1]
                screens[output]=tuple(map(int,m.groups()[1:]))
            continue
        if not output or not output.startswith('HDMI'):continue
        m=re.fullmatch(r'\s+(\d+)x(\d+)(i?)\s+(.+)',line)
        if not m:continue
        for hz in m[4].split():
            if not re.fullmatch(r'\d+(?:\.\d+)?[*+]*',hz):continue
            mode=(int(m[1]),int(m[2]),float(hz.rstrip('*+')),m[3])
            if '*' in hz:current=mode
            if not m[3]:modes.append(mode)
    lcd=next((s for s in screens if s.startswith('eDP')),None)
    hdmi=next((s for s in screens if s.startswith('HDMI')),None)
    if len(screens)!=2 or not lcd or not hdmi or not current or not modes:return
    w,h=current[:2]
    if screens[hdmi]!=(w,h,0,0) or screens[lcd]!=(1024,600,w,0):return
    # Prefer the largest progressive frame, then the rate nearest 60 Hz.
    best=max(modes,key=lambda m:(m[0]*m[1],-abs(m[2]-60)))
    return lcd,hdmi,current,best

def run(*args):
    return subprocess.check_output(args,timeout=4,encoding='utf-8',errors='replace')

def query():
    return layout(run('/usr/bin/xrandr','--query'))

def switch(lcd,hdmi,mode):
    w,h,hz,suffix=mode
    run('/usr/bin/xrandr','--output',hdmi,'--mode',f'{w}x{h}{suffix}','--rate',str(hz),
        '--pos','0x0','--output',lcd,'--pos',f'{w}x0')
    run('/usr/bin/xinput','map-to-output','K4FP Capacitive TouchScreen',lcd)

def native_map():
    initial=query()
    if not initial:return
    lcd,hdmi,old,best=initial
    if old[:2]==best[:2] and not old[3]:return
    if old[0]*old[1]>best[0]*best[1]:return
    run('/usr/bin/xinput','list-props','K4FP Capacitive TouchScreen')
    try:
        switch(lcd,hdmi,best)
        active=query()
        if not active or active[:2]!=initial[:2] or active[2][:2]!=best[:2]:
            switch(lcd,hdmi,old)
            return
    except (OSError,subprocess.SubprocessError):
        switch(lcd,hdmi,old)
        return
    # The pipe closes on normal exit and if the PAN process dies.
    try:
        sys.stdin.buffer.read(1)
    finally:
        now=query()
        if now and now[:3]==active[:3]:switch(lcd,hdmi,old)
