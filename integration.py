"""Exercise station socket, PCM, K4 decoder and reporting queue without a radio."""
import asyncio
import json
from pathlib import Path
import sys
import tempfile
import time
import wave

base=Path(__file__).resolve().parent
sys.path.insert(0,str(base/'build/transport'))
import station
import wspr
import driver

async def main(root):
    service=station.Station(root,root)
    service.sources=[root]
    sock=root/'demo.sock'
    server=await asyncio.start_unix_server(service.client,str(sock))
    async with server:
        reader,writer=await asyncio.open_unix_connection(str(sock))
        async def command(op,**fields):
            writer.write(json.dumps(dict(op=op,**fields)).encode()+b'\n')
            return json.loads(await reader.readline())
        cfg=dict(station.DEFAULT,call='WA1XYZ',grid='CN87',psk=True,wsprnet=True)
        reply=await command('save',config=cfg)
        assert not reply['error'] and reply['config']==cfg
        assert (await command('arm'))['error']
        assert not (await command('poll'))['armed']
        writer.close()
        await writer.wait_closed()
        slot=int(time.time())//120*120
        wav=root/'fixture.wav'
        wspr.render(wav,'K1ABC','FN42',37,1500)
        link=driver.Link(service)
        link.dial=link.last_fa=14095600
        service.buffer=bytearray()
        waterfall=[]
        with wave.open(str(wav),'rb') as f:
            for i in range(5650):
                raw=f.readframes(240)
                # Reverse the K4 audio scaling before creating a synthetic EM1 packet.
                samples=memoryview(raw).cast('h')
                stereo=driver.array.array('h',(v//16 for v in samples for _ in range(2)))
                packet=bytes((1,1,i%256,1,240,0,0))+stereo.tobytes()
                serial=service.serial
                link.receive(packet)
                if serial!=service.serial:
                    waterfall.append(service.levels)
        assert len(service.buffer)==113*24000 and len(waterfall)>100
        (base/'build/waterfall.json').write_text(json.dumps(waterfall[-78:]))
        station.BASE=root
        rt=base.parent/'K4 Firmware/analysis/kui-runtime-cache'
        out=base/'build'
        decoder=root/'wsprd'
        decoder.write_text(f'#!/bin/sh\nexec qemu-x86_64 -L "{rt}" "{rt}/lib/ld-linux-x86-64.so.2" --library-path "{out}:{rt}/lib:{rt}/usr/lib" "{out}/wsprd" "$@"\n')
        decoder.chmod(0o700)
        await service.decode(bytes(service.buffer),slot,'20',cfg)
        reader,writer=await asyncio.open_unix_connection(str(sock))
        reply=await command('poll')
        assert reply['history'],reply['net']
        assert reply['history'][0][6:]==['K1ABC','FN42',37],reply['net']
        assert reply['paths'][0]['rx_sign']=='WA1XYZ'
        assert all(q.qsize()==1 for q in service.queues.values())
        assert (await command('poll',revision=reply['revision'])).get('history') is None
        service.gap()
        assert service.buffer is None
        writer.close()
        await writer.wait_closed()
        service.db.close()
        print('Socket, settings, 5650 PCM frames, waterfall, x86-64 decode, history, map and upload queues passed')

with tempfile.TemporaryDirectory() as folder:
    asyncio.run(main(Path(folder)))
