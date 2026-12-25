"""Prepare a dedicated WSPR copy of the existing K4 transport. Never edit FT8."""
from pathlib import Path
import shutil

base=Path(__file__).resolve().parent
out=base/'build/transport'
out.mkdir(parents=True,exist_ok=True)
src=base.parent/'K4 Firmware/K4-FT8/receiver'
for name in ['stream.py','credentials.py','shared_audio.py']:
    shutil.copyfile(src/name,out/name)
code=(src/'live_tx.py').read_text()
def change(a,b):
    global code
    assert code.count(a)==1,a
    code=code.replace(a,b)

change('STATE_KEYS = ("FA",','STATE_KEYS = ("PC", "FA",')
change('async def poll_cat(reader, writer, keys, prefix=""):',
       '''async def poll_cat(reader, writer, keys, prefix=""):
    if "PC" in keys:
        prefix = "K41;" + prefix  # include L/H/X range on power readback''')
change('def cat_field(field):','''def cat_field(field):
    if re.fullmatch(r"PC[0-9]{3}[LHX]",field):
        return "PC",field[2:]''')
change('FT8_MENU = [','''from wspr import DIALS
FT8_DIALS = {band+"m":hz for band,hz in DIALS.items()}
FT8_MENU = [''')
change('require(self.mode == read_mode(self.root, self.dial), "Digital mode changed before TX")\n            verify_slot(utc, time.time(), self.mode, recheck=True)',
       '''require(self.mode=="WSPR" and self.dial in DIALS.values(), "Invalid WSPR dial")
            require(utc==self.slot and -.25 <= time.time()-utc <= .65, "Missed WSPR key window")''')
# No standalone FT8 controller or external message dispatcher in the WSPR package.
code=code[:code.index('    async def perform(self):')]+code[code.index('    async def run(self):',code.index('    async def perform(self):')):code.index('class Server:')]+code[code.index('def notify('):code.index('async def serve(root):')]
(out/'live_tx.py').write_text(code)
