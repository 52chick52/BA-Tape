"""Run python3 Tests/signals.py ./measure Results (NumPy required).

One-second coherent FFTs at a fixed -12 dBFS threshold. All peaks are sample
peaks. Values below -180 dB are reported at the measurement floor.
"""
import csv
from pathlib import Path
import subprocess
import sys
import numpy as np

RATES = (44100, 48000, 88200, 96000, 176400, 192000)
LIMIT = 10 ** (-12 / 20)
DELAY = 40


def db(x):
    return 20 * np.log10(max(float(x), 1e-9))


def render(exe, rate, soft, signal, trim=0):
    # Repeat the tail and start so interpolation sees a continuous sine at
    # both ends of the measured window. Leave time for control smoothing.
    n = min(len(signal), rate // 4)
    x = np.r_[signal[-n:], signal, signal[:n]].astype('<f4')
    args = [exe, str(rate), '-12', str(soft), str(trim)]
    y = np.frombuffer(subprocess.check_output(args, input=x.tobytes()), '<f4')
    assert len(y) == len(x) and np.isfinite(y).all(), args
    return y[n + DELAY:n + DELAY + len(signal)].astype(float)


def folded(x):
    # With a 10,007 Hz source even H2 lies above 20 kHz. In-band energy
    # outside the tone therefore counts folded products plus noise.
    s = abs(np.fft.rfft(x.astype(float)))
    fundamental = s[10007]
    s[10007] = 0
    return db(np.sqrt(np.sum(s[20:20001]**2)) / fundamental)


def measure(exe, rate, soft, tables):
    mode = 'soft' if soft else 'hard'
    key = (rate, mode)
    t = np.arange(rate) / rate
    freqs = [20, 63, 125, 250, 500, 997, 4000, 10000, 16000, 19000, 20000]
    x = sum(.003 * np.sin(2 * np.pi * f * t) for f in freqs).astype('<f4')
    y = render(exe, rate, soft, x)
    assert np.array_equal(y, x), ('under-threshold null', key, max(abs(y - x)))
    a, b = abs(np.fft.rfft(x.astype(float))), abs(np.fft.rfft(y))
    for f in freqs:
        tables['response'].append((*key, f, db(b[f] / a[f])))

    for level in (-11, -6, -1):
        x = 10 ** (level / 20) * np.sin(2 * np.pi * 997 * t)
        y = render(exe, rate, soft, x)
        assert np.max(abs(y)) <= LIMIT + 1e-6, ('sine sample ceiling',key,level)
        s = 2 * abs(np.fft.rfft(y)) / rate
        h3 = db(s[3 * 997] / s[997])
        assert abs(y.mean()) < 1e-5 and s[997] > .1, ('DC or gain', key, level)
        peak = np.max(abs(y))
        if level == -6:
            assert h3 > -60 and peak < .45, ('no clipping', key, h3)
        tables['tones'].append((*key, level, db(peak), db(s[997]), h3, db(abs(y.mean()))))

    x = (.5 * np.sin(2 * np.pi * 10007 * t)).astype('<f4')
    naive = folded(np.clip(x, -LIMIT, LIMIT))
    actual = folded(render(exe, rate, soft, x))
    if not soft and rate <= 48000:
        assert naive - actual > 6, ('alias rejection', key, naive, actual)
    tables['folded'].append((*key, naive, actual, naive - actual))

    for name, pulse in [('impulse', np.ones(1)), ('step', np.ones(rate // 100)),
                        ('decay', np.exp(-40 * t[:rate // 4]) * np.cos(2*np.pi*100*t[:rate // 4]))]:
        x = np.zeros(rate)
        x[rate // 3:rate // 3 + len(pulse)] = pulse
        y = render(exe, rate, soft, x)
        peak = db(np.max(abs(y)))
        assert -60 < peak < -11.999 and np.max(abs(y[-rate // 4:])) < 1e-6, ('transient', key, name)
        tables['transients'].append((*key, name, peak, peak + 12))
        if name == 'decay':
            for gain in (-6, 6):
                z = render(exe, rate, soft, x, gain)
                assert np.max(abs(z - y * 10 ** (gain / 20))) < 1e-5, ('trim', key, gain)

    # Check a range of operating points after the finite FIR response settles.
    # Hard and Soft coincide outside the knee. Both must be odd functions.
    levels = np.array([-1.8, -1.25, -1., -.75, -.5, 0., .5, .75, 1., 1.25, 1.8])
    x = np.repeat(LIMIT * levels, 512)
    measured = render(exe, rate, soft, x).reshape(-1, 512)[:,256] / LIMIT
    mag = abs(levels)
    expected = np.where(mag <= .75, mag, np.where(mag >= 1.25, 1, mag - (mag-.75)**2))
    if not soft:
        expected = np.minimum(mag, 1.)
    assert np.max(abs(measured - np.sign(levels) * expected)) < 1e-5, ('curve', key)
    for a, b in zip(levels, measured):
        tables['curve'].append((*key, a, b))


if __name__ == '__main__':
    exe, folder = sys.argv[1:]
    out = Path(folder)
    out.mkdir(parents=True, exist_ok=True)
    tables = {
        'curve': [['rate', 'mode', 'input_over_threshold', 'output_over_threshold']],
        'response': [['rate', 'mode', 'Hz', 'gain_dB']],
        'tones': [['rate', 'mode', 'input_peak_dBFS', 'output_peak_dBFS', 'fundamental_dBFS', 'H3_dBc', 'dc_dBFS']],
        'folded': [['rate', 'mode', 'naive_hard_dBc', 'processed_dBc', 'reduction_vs_naive_hard_dB']],
        'transients': [['rate', 'mode', 'pulse', 'output_peak_dBFS', 'peak_minus_threshold_dB']],
    }
    for rate in RATES:
        for soft in (0, 1):
            measure(str(Path(exe).resolve()), rate, soft, tables)
    for name, rows in tables.items():
        with (out / (name + '.csv')).open('w', newline='') as f:
            csv.writer(f, lineterminator='\n').writerows(rows)
    print('Six rates × two modes passed null, trim, DC, clipping and transient checks.')
    print('Hard clipping at 48 kHz reduced in-band alias + noise by %.2f dB vs naive.' % tables['folded'][3][-1])
    print('Largest tested transient sample peak minus threshold: %+.2f dB.' %
          max(row[-1] for row in tables['transients'][1:]))
