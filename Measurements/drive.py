"""Check the full Drive range on a calibrated tone in 1% increments."""
import csv, sys
import numpy as np
from tones import at, render, sine, spec

x = np.tile(at(sine(1000)), 3)
writer = csv.writer(sys.stdout, lineterminator='\n')
writer.writerow(['mode','drive_percent','THD_percent','peak_change_dB'])
for mode in (0, 1):
    previous = 0
    for d in range(101):
        y = render(sys.argv[1],x,mode,d,0)[-48000:]
        s = spec(y)
        thd = np.linalg.norm(s[2000:20001:1000])/s[1000]*100
        peak = 20*np.log10(max(abs(y))/max(abs(x)))
        writer.writerow([('Track','Master')[mode],d,thd,peak])
        assert thd > previous or d == 0, (mode,d,previous,thd)
        previous = thd
