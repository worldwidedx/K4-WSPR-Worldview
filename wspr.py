"""Standalone K4 WSPR-2 codec and file-backed bench session. No radio I/O."""
import argparse
import array
import datetime as dt
import json
import math
from pathlib import Path
import re
import sqlite3
import subprocess
import sys
import tempfile
import wave

RATE = 12000
SYMBOL = 8192
DIALS = dict(zip(("160", "80", "40", "30", "20", "17", "15", "12", "10", "6"),
                 (1836600, 3568600, 7038600, 10138700, 14095600, 18104600,
                  21094600, 24924600, 28124600, 50293000)))
# WSPR sync sequence, matching WSJT-X lib/wsprd/wsprsim_utils.c.
SYNC = ("11000000100011100010" "01011110000000100101"
        "00000010110011010001" "10100001101010101001"
        "00101100011010100010" "00001001001110110011"
        "01000111000001010011" "00000001101011000110" "00")
ORDER = sorted(range(162), key=lambda i: format(i, '08b')[::-1])


def symbols(call, grid, dbm):
    if not re.fullmatch(r'[A-Z0-9]?[A-Z0-9][0-9][A-Z]{1,3}', call):
        raise ValueError("Use a standard callsign")
    if not re.fullmatch(r'[A-R]{2}[0-9]{2}', grid):
        raise ValueError("Use a four-character grid")
    if dbm < 0 or dbm > 60 or dbm % 10 not in (0, 3, 7):
        raise ValueError("Invalid WSPR power")
    padded = (call if call[2].isdigit() else ' ' + call).ljust(6)
    alphabet = '0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ '
    n = 0
    for c, radix in zip(padded, (37, 36, 10, 27, 27, 27)):
        n = n * radix + alphabet.index(c) - (10 if radix == 27 else 0)
    x, y = ((ord(grid[i])-65)*10 + int(grid[i+2]) for i in range(2))
    payload = (n << 22) | (((179-x)*180+y)*128 + dbm + 64)
    tones = list(map(int, SYNC))
    positions = iter(ORDER)
    state = 0
    for bit in format(payload, '050b') + '0'*31:
        state = (state << 1) | int(bit)
        for polynomial in (0xf2d05351, 0xe4613c47):
            tones[next(positions)] += 2 * (bin(state & polynomial).count('1') & 1)
    return tones


def pcm(tones, hz):
    """Continuous phase, signed 16-bit LE. WSJT-X Tx Freq is the center."""
    if not 1400 <= hz <= 1600:
        raise ValueError("Tone outside WSPR window")
    phase = 0.0
    for index, tone in enumerate(tones):
        step = 2*math.pi*(hz/RATE + (tone-1.5)/SYMBOL)
        block = array.array('h', (int(16000*math.sin(phase+i*step)) for i in range(SYMBOL)))
        phase = (phase + SYMBOL*step) % (2*math.pi)
        for i in range(120):
            if index == 0:
                block[i] = int(block[i]*i/120)
            if index == 161:
                block[-1-i] = int(block[-1-i]*i/120)
        if sys.byteorder != 'little':
            block.byteswap()
        yield block.tobytes()


def render(path, call, grid, dbm, hz):
    tones = symbols(call, grid, dbm)
    with wave.open(str(path), 'wb') as out:
        out.setparams((1, 2, RATE, RATE*120, 'NONE', 'NONE'))
        out.writeframesraw(bytes(2*RATE))
        for block in pcm(tones, hz):
            out.writeframesraw(block)
        out.writeframesraw(bytes(2*(119*RATE - SYMBOL*162)))


def decode(decoder, path, band, history):
    # Isolate wsprd's writable scratch files from other decoders.
    with tempfile.TemporaryDirectory() as work:
        result = subprocess.run([decoder, '-f', '%.6f' % (DIALS[band]/1e6),
                                 str(path.resolve())], cwd=work, timeout=90,
                                capture_output=True, text=True, check=True)
    db = sqlite3.connect(str(history))
    try:
        db.execute("""CREATE TABLE IF NOT EXISTS rx (
            day TEXT, utc TEXT, snr INTEGER, dt REAL, mhz REAL, drift INTEGER,
            call TEXT, grid TEXT, dbm INTEGER, UNIQUE(day,utc,mhz,call,grid,dbm))""")
        # One synthesized beacon per file. wsprd can also report a weaker
        # copy a few Hz away. Keep the strongest match per message here.
        current = {}
        for line in result.stdout.splitlines():
            fields = line.split()
            if len(fields) != 8 or not re.fullmatch('[0-9]{4}', fields[0]):
                continue
            utc, snr, offset, freq, drift, call, grid, power = fields
            key = (call, grid, int(power))
            if key not in current or int(snr) > current[key][2]:
                current[key] = (path.stem[:6], utc, int(snr), float(offset), float(freq),
                                int(drift), *key)
        db.executemany('INSERT OR IGNORE INTO rx VALUES (?,?,?,?,?,?,?,?,?)', current.values())
        db.commit()
        return list(current), db.execute('SELECT * FROM rx ORDER BY day DESC,utc DESC,rowid DESC LIMIT 8').fetchall()
    finally:
        db.close()


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('call')
    parser.add_argument('grid')
    parser.add_argument('power', type=int)
    parser.add_argument('hz', type=int)
    parser.add_argument('band', choices=DIALS)
    parser.add_argument('--decoder', default='wsprd')
    parser.add_argument('--directory', type=Path, default=Path('bench'))
    args = parser.parse_args()
    args.directory.mkdir(parents=True, exist_ok=True)
    now = dt.datetime.now(dt.timezone.utc)
    slot = now.replace(minute=now.minute//2*2)
    with tempfile.TemporaryDirectory() as work:
        wav = Path(work) / slot.strftime('%y%m%d_%H%M.wav')
        render(wav, args.call, args.grid, args.power, args.hz)
        current, history = decode(args.decoder, wav, args.band, args.directory/'bench.sqlite')
    print(json.dumps(dict(matched=(args.call, args.grid, args.power) in current, history=history)))
