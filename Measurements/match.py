"""python3 match.py /path/to/old /path/to/candidate > equal-third.csv
Compare at the same observed third harmonic from a -18 dBFS RMS sine to avoid
rewarding a candidate for doing less saturation. No equality of timbre implied.
"""
from tones import *
def h3(binary,m,d):
    y=segments(render(binary,sectioned([at(sine(1000))]),m,d,0))[0]
    a=spec(y)
    return db(a[3000]/a[1000])
def fit(binary,m,target):
    lo,hi=0.,100.
    if h3(binary,m,hi) < target:
        return None
    for i in range(12):
        mid=(lo+hi)/2
        if h3(binary,m,mid)>target:hi=mid
        else:lo=mid
    return round(.5*(lo+hi),3)
out=None
for m,d in [(0,30),(0,50),(0,75),(1,50),(1,75)]:
    target=h3(sys.argv[1],m,d)
    for i,exe in enumerate(sys.argv[1:]):
        drive=d if not i else fit(exe,m,target)
        if drive is None:
            print('No match possible',exe,m,d,file=sys.stderr)
            continue
        row=stats(exe,m,drive)
        row['reference_drive']=d
        if out is None:
            out=csv.DictWriter(sys.stdout,fieldnames=row.keys(),lineterminator='\n');out.writeheader()
        out.writerow(row);sys.stdout.flush()
