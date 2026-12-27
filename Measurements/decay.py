"""Probe steady offset and decay after a loud asymmetric burst at every quality.
Run with python3 Measurements/decay.py ./measure > decay.csv
"""
import csv
import subprocess
import sys
import numpy as np

def probe(rate, mode, q):
    t = np.arange(rate, dtype=float) / rate
    # Learn on a sine, then hit the tape with an asymmetric pulse train.
    reference = .178 * np.sin(2*np.pi*1000*t)
    pulse = np.exp(-120 * (t % .1)) * np.sin(2*np.pi*80*t)
    signal = np.r_[reference, reference, 2 * pulse, np.zeros(rate)]
    args = [sys.argv[1], str(q), str(mode), str(rate), "1", "1", "1"]
    data = subprocess.check_output(args, input=signal.astype("<f4").tobytes())
    audio = np.frombuffer(data, "<f4").astype(float)
    assert len(audio) == len(signal) and np.isfinite(audio).all()
    # Leave 0.5 s for gain and calibration to settle after learning.
    offset = abs(np.mean(audio[rate*3//2+40:rate*2+40]))
    tail = max(abs(audio[rate*7//2+40:]))
    assert offset < 1e-5 and tail < 1e-5, (rate,mode,q,offset,tail)
    return offset, tail

if __name__ == '__main__':
    writer = csv.writer(sys.stdout, lineterminator='\n')
    writer.writerow(('sample_rate', 'mode', 'factor', 'offset_linear', 'peak_after_half_second_linear'))
    for rate in (44100, 48000, 88200, 96000, 176400, 192000):
        for mode in (0, 1):
            for q in range(4):
                writer.writerow((rate, ('Track','Master')[mode], 2**q, *probe(rate,mode,q)))
