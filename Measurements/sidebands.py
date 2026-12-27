"""python3 Measurements/sidebands.py match.csv old/measure new/measure > sweep.csv
Analyse an independent range of tones, using the Drive settings from match.py.
"""
import csv, itertools, sys
import numpy as np
from tones import at, db, sine, sectioned, segments, render, spec

def sidebands(binary, mode, drive, grid):
    signals = [at(ratio * sine(lo, .31) + sine(hi, -.13)) for lo, hi, ratio in grid]
    samples = segments(render(binary, sectioned(signals), int(mode == 'Master'), float(drive), 0))
    for (lo, hi, _), y in zip(grid, samples):
        s = spec(y)
        bins = hi + lo * np.r_[-8:0, 1:9]
        yield db(np.linalg.norm(s[bins]) / s[hi])

if __name__ == '__main__':
    grid = list(itertools.product((47, 82, 109, 173, 233), (3103, 5101, 7393, 9913), (1, 4)))
    with open(sys.argv[1]) as f:
        pairs = list(csv.DictReader(f))
    assert len(pairs) % 2 == 0
    writer = csv.writer(sys.stdout, lineterminator='\n')
    writer.writerow(['mode','old_drive','new_drive','bass_Hz','treble_Hz','amplitude_ratio',
                     'old_dBc','new_dBc','reduction_dB'])
    for old, new in zip(pairs[::2], pairs[1::2]):
        mode = old['mode']
        assert mode == new['mode'] and abs(float(old['H3_dBc'])-float(new['H3_dBc'])) < .01
        a = sidebands(sys.argv[2], mode, old['drive'], grid)
        b = sidebands(sys.argv[3], mode, new['drive'], grid)
        for pair, x, y in zip(grid, a, b):
            writer.writerow([mode,old['drive'],new['drive'],*pair,round(x,4),round(y,4),round(x-y,4)])
