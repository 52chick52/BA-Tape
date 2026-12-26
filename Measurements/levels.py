"""Run with python3 level.py /path/to/measure. Level sweep following a common calibration."""
import numpy as np,subprocess,sys,csv
sr=48000
def db(x): return 20*np.log10(max(1e-12,x))
def magnitude(y): return abs(np.fft.rfft(y[-sr:]))*2/sr
def drive(x,d,m,ag):
    y=subprocess.check_output([sys.argv[1],*map(str,(1,m,sr,d,1,ag))],input=x.astype('<f4').tobytes())
    return np.frombuffer(y,'<f4').astype(float)
def tone(f,rms):
    return np.sqrt(2)*10**(rms/20)*np.sin(2*np.pi*f*np.arange(sr*2)/sr)
writer=csv.writer(sys.stdout)
writer.writerow(['mode','drive_percent','tone_hz','test_rms_dbfs','THD_percent','fundamental_gain_db','third_dBc','fifth_dBc','peak_gain_db'])
for m in (0,1):
 for d in (0,.25,.50,.75,1.):
  for f in (100,1000,5000):
   for level in (-30,-18,-6):
    x=np.r_[tone(1000,-18),tone(f,level)]
    y=drive(x,d,m,0)
    assert np.all(np.isfinite(y))
    if d==0:assert np.array_equal(y[40:],x[:-40].astype('<f4'))
    a=magnitude(x);b=magnitude(y)
    h=b[f:sr//2:f]/b[f]
    writer.writerow(['Master' if m else 'Track',round(d*100),f,level,np.linalg.norm(h[1:])*100,db(b[f]/a[f]),db(h[2]),db(h[4]) if len(h)>4 else '',db(max(abs(y[-sr:]))/max(abs(x[-sr:])))])
