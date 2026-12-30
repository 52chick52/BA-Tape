#pragma once
// Included after the transient matcher in Drums.h. All analysis is offline,
// after capture. The render callback gets only a static shift, sign and pole.
namespace ba::drum_detail {
struct BandBin {
    double aa=0,bb=0;
    Complex cross{};
    void add(Complex a,Complex b) {
        aa+=std::norm(a);bb+=std::norm(b);cross+=std::conj(a)*b;
    }
    double shared() const {return std::sqrt(aa*bb);}
};
struct Spectrum {
    std::vector<Complex> a,b;
};

// Use a common time window around each paired onset. Keep the tail of the
// resonance: the first 2-3 ms of broadband stick noise can have a completely
// different relationship from the ringing that follows.
inline Phase resonance(const float* a,const float* b,int n,double sr,
                       const std::vector<Pair>& pairs,double onset,Phase initial) {
    if(pairs.size()<3 || std::abs(onset)>.020*sr)return initial;
    constexpr int size=2048;
    const int step=std::max(1,int(std::round(sr/12000.)));
    const double rate=sr/step,bin=rate/size;
    const int shift=int(std::round(onset)),end=int(520/bin);
    const int pre=int(rate*.009),length=std::min(size-pre,int(.096*rate));
    FFT fft(size);
    std::vector<BandBin> band(end);
    std::vector<Spectrum> events;
    std::vector<Complex> x(size),y(size);
    for(auto hit:pairs) {
        if(std::abs(hit.lag-onset)>.0015*sr) continue;
        std::fill(x.begin(),x.end(),0.);
        std::fill(y.begin(),y.end(),0.);
        double initialX=0,initialY=0,ringX=0,ringY=0;
        for(int i=-pre;i<length;++i) {
            double u=0,v=0;
            for(int j=0;j<step;++j) {
                int k=hit.guide+i*step+j;
                if(k>=0&&k<n)u+=a[k];
                if(k+shift>=0&&k+shift<n)v+=b[k+shift];
            }
            if(i>=0 && i<.005*rate) {initialX+=u*u;initialY+=v*v;}
            if(i>=.005*rate && i<.045*rate) {ringX+=u*u;ringY+=v*v;}
            double w=std::min({1.,(i+pre)/(.005*rate),(length-i)/(.030*rate)});
            w=.5-.5*std::cos(pi*w);
            x[i+pre]=u*w;y[i+pre]=v*w;
        }
        if(!(initialX>0&&initialY>0&&ringX>.07*initialX&&ringY>.07*initialY))continue;
        fft.run(x);fft.run(y);
        for(int k=1;k<end;++k)band[k].add(x[k],y[k]);
        events.push_back({{x.begin(),x.begin()+end},{y.begin(),y.begin()+end}});
    }
    if(events.size()<3 || 3*events.size()<2*pairs.size())return initial;
    // Find a low resonance present in BOTH solo tracks. Looking only at
    // their sum would hide the very notch we want to detect.
    int peak=0;
    double maximum=0,totalA=0,totalB=0;
    for(int k=1;k<end-1;++k) {
        if(k*bin<58)continue;
        totalA+=band[k].aa;totalB+=band[k].bb;
        double s=band[k-1].shared()+2*band[k].shared()+band[k+1].shared();
        if(k*bin>=90 && k*bin<=360 && s>maximum) {maximum=s;peak=k;}
    }
    if(!peak || !std::isfinite(maximum))return initial;
    const int radius=std::max(2,int(std::round(peak*.085)));
    const int lo=peak-radius,hi=peak+radius;
    double aa=0,bb=0,hz=0,weight=0;
    Complex sum{};
    for(int k=lo;k<=hi;++k) {
        aa+=band[k].aa;bb+=band[k].bb;sum+=band[k].cross;
        hz+=k*bin*band[k].shared();weight+=band[k].shared();
    }
    if(!(aa>.14*totalA && bb>.14*totalB && weight>0 &&
         std::abs(sum)>.55*std::sqrt(aa*bb)))return initial;
    hz/=weight;
    // Measure whether the two channels reinforce or cancel each other.
    // The sign of this term matters. Absolute correlation discards it.
    const double aligned=shift/sr;
    auto response=[&](const Phase& p,int k,const Rotation& rot) {
        double radians=2*pi*k*bin;
        auto z=std::polar(1.,radians*(p.advance-aligned))*rot.response(radians/sr);
        return p.invert?-z:z;
    };
    auto interaction=[&](const Phase& p) {
        Rotation rot;rot.prepare(sr,p.poleHz);
        double v=0;
        for(int k=lo;k<=hi;++k)v+=(band[k].cross*response(p,k,rot)).real();
        return std::clamp(2*v/(aa+bb),-1.,1.);
    };
    double before=interaction(Phase{}),baseline=interaction(initial);
    double timing=aligned;
    // Retain the exact broadband timing of a coherent attack. With two
    // different attacks avoid moving one when both starts already coincide.
    bool mic=initial.confidence>0 && initial.layers==0;
    if(mic && std::abs(initial.advance-aligned)<.0015)timing=initial.advance;
    else if(std::abs(timing)<.00030)timing=0;
    Phase best=initial;
    double bestSum=baseline;
    const double diffMs=1000.*std::abs(timing-initial.advance);
    double bestScore=baseline-(mic?0:std::min(.25,.20*diffMs));
    if(!initial.confidence)bestScore=-1;
    // Select rotation at fixed onset timing. Keep the broadband sign for
    // reliably correlated attacks. An all-pass can then repair cancellation
    // at the body without inverting the crack as well.
    auto trial=[&](double pole) {
        Phase p=initial;
        p.advance=float(std::clamp(timing,-.020,.020));
        p.poleHz=float(pole);
        if(!p.confidence)p.invert=sum.real()<0;
        double v=interaction(p);
        double score=v-(pole>0?.055:0.);
        if(score>bestScore+.0001) {best=p;bestSum=v;bestScore=score;}
    };
    trial(0);
    for(int j=-24;j<=24;++j) {
        double pole=hz*std::exp2(j/16.);
        if(pole>=55 && pole<=650)trial(pole);
    }
    if(best.poleHz>0 || !initial.confidence || best.advance!=initial.advance) {
        // Reject overfitting one unusually loud strike. Check the signed
        // improvement against each individual hit, with its own energy.
        Rotation rot;rot.prepare(sr,best.poleHz);
        int consistent=0;
        for(auto& h:events) {
            double g=0,f=0,c=0;
            for(int k=lo;k<=hi;++k) {
                g+=std::norm(h.a[k]);f+=std::norm(h.b[k]);
                c+=(std::conj(h.a[k])*h.b[k]*response(best,k,rot)).real();
            }
            if(c>.28*std::sqrt(g*f))++consistent;
        }
        if(consistent*4<3*int(events.size()) || bestSum<.22 ||
           (initial.confidence && bestSum<baseline-.035) ||
           (!initial.confidence && (before>-.06 || bestSum<.38))) {
            best=initial;bestSum=baseline;
        } else if(!best.confidence) {
            best.layers=consistent;best.confidence=.6f;
        }
    }
    if(best.confidence>0) {
        best.bodyHz=float(hz);best.before=float(before);best.after=float(bestSum);
        Rotation applied;applied.prepare(sr,best.poleHz);
        // Store solo power and signed cross terms for a two-track preview.
        // Flipping one channel negates just the aligned cross term.
        double scale=1.e-24;
        const Phase raw{};const Rotation none{};
        for(int i=0;i<Phase::points;++i) {
            double u=(60+10*i)/bin;
            int first=int(u);
            double e=0,orig=0,out=0;
            for(int k=first;k<=first+1;++k) {
                double w=1.-std::abs(u-k);
                e+=w*(band[k].aa+band[k].bb);
                orig+=2*w*(band[k].cross*response(raw,k,none)).real();
                out+=2*w*(band[k].cross*response(best,k,applied)).real();
            }
            scale=std::max(scale,e);
            best.plot[i]={float(e),float(orig),float(out)};
        }
        for(auto& point:best.plot) {
            point.solo/=scale;point.original/=scale;point.aligned/=scale;
        }
    }
    return best;
}
} // namespace ba::drum_detail
