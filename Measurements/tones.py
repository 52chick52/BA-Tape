"""python3 tones.py /path/to/measure [/path/to/other/measure ...]
Standalone synthetic probes of BA Tape's command-line measure target. Output CSV on stdout.
48 kHz mono, 2x, 100% wet, no output trim, common -18 dBFS RMS 1 kHz calibration.
"""
import csv, sys, subprocess
import numpy as np
rate=48000
sec=np.arange(rate)*2*np.pi/rate
sine=lambda hz,phase=0: np.sin(sec*hz+phase)
rms=lambda x: np.sqrt(np.mean(x*x))
def at(x,dB=-18):
    return x*(10**(dB/20)/rms(x))
def db(g):
    return 20*np.log10(max(g,1e-9))
def spec(x):
    return abs(np.fft.rfft(x))*2/rate
def render(binary, x, mode, drive, ag):
    x=x.astype('<f4')
    run=subprocess.run([binary,*map(str,[1,mode,rate,drive/100,1,ag])],input=x.tobytes(),stdout=subprocess.PIPE,check=True)
    y=np.frombuffer(run.stdout,'<f4')
    assert len(y)==len(x) and np.isfinite(y).all()
    if drive==0: assert np.array_equal(y[40:],x[:-40])
    return y.astype(float)
def sectioned(xs):
    # Repeat preceding 0.1 s of the same section to flush the prior filter state.
    return np.concatenate([np.tile(at(sine(1000)),2)] + [np.r_[x[-4800:],x] for x in xs]+[np.zeros(40)])
def segments(y):
    return y[2*rate+40:].reshape(-1,52800)[:,4800:]
def pulses():
    i=np.arange(rate)%4800
    return at(np.exp(-i/800)*(sine(100)+.3*sine(370)+.4*sine(5000)),-18)
def stats(binary,mode,drive):
    data={'binary':binary,'mode':('Track','Master')[mode],'drive':drive}
    xs=[at(sine(1000),lev) for lev in (-30,-18,-6)]
    xs+=[at(4*sine(60)+sine(7000)),at(1.8*sine(73)+sine(683,.4)+.7*sine(1613,1)+.4*sine(4127,.6)),pulses(),at(sine(10007))]
    ys=segments(render(binary,sectioned(xs),mode,drive,0))
    for x,y,lev in zip(xs[:3],ys[:3],(-30,-18,-6)):
        s=spec(y)
        h=s[1000:20001:1000]/s[1000]
        data[f'THD_{lev}_pct']=np.linalg.norm(h[1:])*100
        data[f'peak_gain_{lev}_dB']=db(max(abs(y))/max(abs(x)))
        if lev==-18:
            data['H2_dBc']=db(h[1])
            data['H3_dBc']=db(h[2])
            data['H5_dBc']=db(h[4])
            data['H7plus_dBc']=db(np.linalg.norm(h[6:]))
            data['H7plus_over_H3_dB']=db(np.linalg.norm(h[6:])/h[2]) if h[2]>1e-6 else ''
            data['dc_dbfs']=db(abs(np.mean(y)))
    # Measure 8 intermodulation sideband pairs of 7 kHz at 60 Hz multiples.
    s=spec(ys[3]);bins=7000+60*np.r_[-8:0,1:9]
    data['imd_sidebands_dBc']=db(np.linalg.norm(s[bins])/s[7000])
    # Off-tone bins include both harmonic and intermodulation products.
    s=spec(ys[4]);carriers=[73,683,1613,4127];energy=np.linalg.norm(s[carriers]);s[carriers]=0
    data['multi_residual_dBc']=db(np.linalg.norm(s[20:20001])/energy)
    data['multi_treble_dBc']=db(np.linalg.norm(s[6000:20001])/energy)
    data['burst_crest_change_dB']=db(max(abs(ys[5]))/rms(ys[5]))-db(max(abs(xs[5]))/rms(xs[5]))
    s=spec(ys[6]);amp=s[10007];s[10007]=0
    data['10k_alias_dBc']=db(np.linalg.norm(s[20:20001])/amp)
    # Linked auto-gain does not imply LUFS or peak matching. Steady vs a real level step.
    x=np.concatenate([np.tile(at(sine(1000),lev),4) for lev in (-18,-6,-18)])
    y=render(binary,np.r_[x,np.zeros(40)],mode,drive,1)[40:]
    for label,stop in [('steady',4),('rise',8),('recover',12)]:
        t=slice((stop-1)*rate,stop*rate)
        data['ag_'+label+'_rms_delta_dB']=db(rms(y[t])/rms(x[t]))
    return {k:(round(float(v),6) if isinstance(v,float) else v) for k,v in data.items()}
if __name__=="__main__":
    out=None
    for binary in sys.argv[1:]:
        for m in (0,1):
            for d in (0,30,50,75,100):
                row=stats(binary,m,d)
                if out is None:
                    out=csv.DictWriter(sys.stdout,fieldnames=row.keys(),lineterminator='\n');out.writeheader()
                out.writerow(row)
                sys.stdout.flush()
