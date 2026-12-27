"""Run with python3 Tests/analyse.py /path/to/measure"""
import numpy as np, sys, subprocess, csv, pathlib
out=pathlib.Path("Results")
out.mkdir(exist_ok=True)
rate=48000
t=np.arange(rate*3)/rate
def tone(f):return np.sin(2*np.pi*f*t)
def run(x,d=.8,m=0,q=1,mix=1,ag=0):
    b=subprocess.check_output([sys.argv[1],*map(str,(q,m,rate,d,mix,ag))],input=x.astype('f').tobytes())
    return np.frombuffer(b,'f').astype(float)
def spec(y):return abs(np.fft.rfft(y[-rate:]))*2/rate
def rms(x):return np.sqrt(np.mean(x*x))
def db(a):return 20*np.log10(np.maximum(a,1e-10))
def table(name,keys):
    f=open(out/(name+'.csv'),'w')
    w=csv.writer(f);w.writerow(keys.split());return w
w=table('sines','mode Hz peak_dBFS drive H2_dBc H3_dBc H5_dBc THD_percent fundamental_gain_dB')
for f in (100,1000,5000):
 for level in (-36,-18,-3):
  a=10**(level/20)
  for d in (.1,.3,.6,1):
   th=[]
   for m in (0,1):
    s=spec(run(a*tone(f),d,m))
    h=s[f::f]/s[f]
    th.append(np.linalg.norm(h[1:])*100)
    w.writerow([m,f,level,d,db(h[1]),db(h[2]),db(h[4]) if len(h)>4 else '',th[-1],db(s[f]/a)])
   if d==1:assert th[0]>th[1]*2
w=table('alias','factor folded_H3_dBc aliased_and_noise_dBc in_band_H2_dBc all_nonfundamental_dBc')
last=0
for q in range(4):
 f=10007
 s=spec(run(.2*tone(f),.85,q=q))
 a=s[f];s[f]=0
 # H2 at 20,014 Hz is a real, in-band harmonic of the asymmetric model.
 # Retain total nonfundamental energy separately. All orders >=3 fold.
 all_other=db(np.linalg.norm(s)/a)
 second=db(s[2*f]/a)
 s[2*f]=0
 total=db(np.linalg.norm(s)/a)
 assert total<last-5
 if q==1:
  assert -55 < second < -38 and total < -68
 last=total
 w.writerow([2**q,db(s[rate-3*f]/a),total,second,all_other])
w=table('response','Hz drive mode gain_dB')
for f in (20,50,100,250,500,1000,2000,4000,8000,12000,16000,18000,20000):
 for d in (0,.3,.8):
  for m in (0,1):w.writerow([f,d,m,db(spec(run(.2*tone(f),d,m))[f]/.2)])
w=table('dynamics','signal mode peak_out rms_change_dB compensated_change_dB')
rng=np.random.default_rng(42)
imp=np.zeros_like(t);imp[::2400]=1
for name,x in [('impulse',imp),('steady',.2*tone(440)),('step',tone(440)*np.where(t<1.5,.08,.4)),('burst',tone(100)*np.exp(-40*(t%.25))),('wide',rng.normal(0,.15,len(t))),('two',.15*(tone(700)+tone(1900)))]:
 for m in (0,1):
  y=run(x,m=m);z=run(x,m=m,ag=1)
  assert np.isfinite(z).all()
  gain=lambda v:db(rms(v[-rate:])/rms(x[-rate:]))
  w.writerow([name,m,max(abs(y)),gain(y),gain(z)])
  if name=='two':
   s=spec(y);print('IM3 pair dBc',m,db(np.linalg.norm(s[[500,3100]])/np.linalg.norm(s[[700,1900]])))
x=.2*tone(1000)
y=run(x)
for mode in (0,1):
 settled=run(np.r_[x,np.zeros(rate)],m=mode)
 active=settled[2*rate:3*rate]
 s=spec(active)
 even=db(s[2000]/s[1000])
 assert (-49 < even < -38) if mode==0 else (-66 < even < -54)
 assert abs(np.mean(active))<1e-6
 assert np.max(abs(settled[3*rate+rate//2:]))<1e-6
for k in (.125,4):
 err=rms((run(x*k)/k-y)[-rate:])/rms(y[-rate:])
 print('calibration relative error',k,db(err));assert err<.001
for q in range(4):
 dry=run(x,0,q=q)
 assert np.array_equal(dry[40:],x[:-40].astype('f'))
 assert np.array_equal(dry,run(x,mix=0,q=q))
 assert np.max(abs(run(x,q=q,mix=.5)-.5*(dry+run(x,q=q))))<1e-6
