import os
from pathlib import Path
import tempfile
import unittest
import wave

import wspr


class Beacon(unittest.TestCase):
    def test_validation(self):
        for msg in [('K1ABC/P','FN42',37), ('K1ABC','FN4',37), ('K1ABC','FN42',35)]:
            with self.assertRaises(ValueError):
                wspr.symbols(*msg)

    def test_frame(self):
        tones = wspr.symbols('K1ABC','FN42',37)
        self.assertEqual(len(tones),162)
        self.assertEqual(set(tones),{0,1,2,3})
        self.assertEqual(''.join(str(t & 1) for t in tones), wspr.SYNC)
        with self.assertRaises(ValueError):
            next(wspr.pcm(tones,1601))

    @unittest.skipUnless(os.getenv('K4_WSPRD'), 'Set K4_WSPRD to run the external decoder')
    def test_round_trip(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder)/'261219_1200.wav'
            for call, grid, dbm, hz, band in [('K1ABC','FN42',37,1500,'20'),
                                               ('WA1XYZ','CN87',30,1440,'40')]:
                wspr.render(path, call, grid, dbm, hz)
                with wave.open(str(path),'rb') as audio:
                    self.assertEqual(audio.getparams()[:4],(1,2,12000,1440000))
                decoded, rows = wspr.decode(os.environ['K4_WSPRD'],path,band,Path(folder)/'rx.db')
                self.assertIn((call,grid,dbm),decoded)
                self.assertEqual(rows[0][6:],(call,grid,dbm))
                self.assertAlmostEqual(rows[0][4]*1e6,wspr.DIALS[band]+hz,delta=1)
            self.assertEqual(len(rows),2)
