#pragma once
#include "Types.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>

// One static correction per capture. All work in this file happens off the
// real-time thread. Never infer a delay from a silent microphone or one hit.
namespace ba {
namespace drum_detail {
using Complex = std::complex<double>;
constexpr double pi = 3.14159265358979323846;

class FFT {
    int n;
    std::vector<int> reverse;
    std::vector<Complex> rotation;
public:
    explicit FFT(int size) : n(size), reverse(n), rotation(n/2) {
        for (int i=1; i<n; ++i)
            reverse[i] = (reverse[i/2] >> 1) + (i%2 ? n/2 : 0);
        for (int i=0; i<n/2; ++i)
            rotation[i] = std::polar(1., -2*pi*i/n);
    }
    void run(std::vector<Complex>& x, bool inverse = false) const {
        for (int i=0; i<n; ++i)
            if (i < reverse[i]) std::swap(x[i],x[reverse[i]]);
        for (int h=1; h<n; h*=2) {
            int stride = n/(2*h);
            for (int i=0; i<n; i+=2*h) {
                for (int k=0; k<h; ++k) {
                    auto w = rotation[k*stride];
                    auto u = x[i+k];
                    auto v = x[i+k+h]*(inverse ? std::conj(w) : w);
                    x[i+k] = u+v;
                    x[i+k+h] = u-v;
                }
            }
        }
        // The inverse intentionally leaves the factor of n in place.
        // The correlation is normalized by the two spectral energies below.
    }
};

// Pick separate attacks from the close mic rather than the usually
// much busier guide. Keep the analysis bounded even on a very long take.
inline std::vector<int> attacks(const float* x, int count, double sr) {
    struct Event { double score; int location; };
    const int step = int(std::round(.0015*sr));
    const int blocks = count/step;
    std::vector<double> e(blocks);
    double maximum = 0;
    for (int k=0; k<blocks; ++k) {
        double p = 0;
        for (int i=0; i<step; ++i) {
            double a = x[k*step+i];
            p += a*a;
        }
        if (!std::isfinite(p)) return {};
        e[k] = p/step;
        maximum = std::max(maximum,e[k]);
    }
    if (maximum < 1.e-9) return {};
    std::vector<Event> events;
    for (int k=0; k+2<blocks; ++k) {
        double after = (3*e[k]+2*e[k+1]+e[k+2])/6;
        if (after < .0025*maximum) continue;
        double before = 0;
        for (int i=1;i<=4 && i<=k;++i) before += e[k-i]*.25;
        double score = std::sqrt(after) - 1.6*std::sqrt(before);
        if (score > .045*std::sqrt(maximum)) events.push_back({score,k*step});
    }
    std::sort(events.begin(),events.end(),[](Event a,Event b){return a.score>b.score;});
    std::vector<int> selected;
    for (auto v : events) {
        bool separate = true;
        for (int j : selected)
            if (std::abs(v.location-j) < sr*.055) separate=false;
        if (separate) selected.push_back(v.location);
        if (selected.size()==18) break;
    }
    return selected;
}

struct Hit { double shift, strength; bool invert; };
struct Analysis {
    int n=1, search, fade, start, length;
    double rate;
    FFT fft;
    std::vector<Complex> a,b;
    explicit Analysis(double sr)
        : search(int(std::ceil(.0215*sr))), fade(int(.003*sr)),
          start(search+fade), length(int(.032*sr)),rate(sr),
          fft(sizeFor(length+2*start)), a(n),b(n) {}
    int sizeFor(int required) {
        while (n<required) n*=2;
        return n;
    }
    double ramp(int distance) const {
        return distance>=fade ? 1. : .5-.5*std::cos(pi*distance/fade);
    }
    Hit compare(const float* guide,const float* follower,int count,int event) {
        const int begin=event-int(.006*rate)-start;
        const int stop=length+2*start;
        std::fill(a.begin(),a.end(),Complex{});
        std::fill(b.begin(),b.end(),Complex{});
        double ea=0,eb=0;
        for (int i=0; i<stop; ++i) {
            const int t=begin+i;
            if (t<0 || t>=count) continue;
            a[i]=guide[t]*ramp(std::min(i,stop-i-1));
            ea+=std::norm(a[i]);
            if (i>=start && i<start+length) {
                b[i]=follower[t]*ramp(std::min(i-start,start+length-i-1));
                eb+=std::norm(b[i]);
            }
        }
        if (!std::isfinite(ea+eb) || std::min(ea,eb)<1.e-11*length) return {};
        fft.run(a);
        fft.run(b);
        // Regularized phase correlation. Do not give an empty or noisy
        // frequency bin the same vote as a well-recorded transient.
        const int high=int(n*std::min(15000./rate,.32));
        const int low=std::max(1,int(50.*n/rate));
        double totalA=0,totalB=0;
        a[0]=a[n/2]=0;
        for (int k=1;k<n/2;++k) {
            if (k<low || k>high) { a[k]=a[n-k]=0; continue; }
            double aa=std::norm(a[k]),bb=std::norm(b[k]);
            const double ra=aa+.12*ea,rb=bb+.12*eb;
            totalA+=aa/ra;
            totalB+=bb/rb;
            a[k]=std::conj(a[k])*b[k]/std::sqrt(ra*rb);
            a[n-k]=std::conj(a[k]);
        }
        double denom=2*std::sqrt(totalA*totalB);
        if (!(denom>8.)) return {};
        fft.run(a,true);
        auto at=[this](int i){return a[(n+i)&(n-1)].real();};
        int index=0;
        for (int i=-search;i<=search;++i)
            if (std::abs(at(i))>std::abs(at(index))) index=i;
        const bool flip=at(index)<0;
        const double sign=flip?-1.:1.;
        double peak=std::abs(at(index));
        if (peak < .09*denom) return {};
        // A periodic resonance or ambiguous reflection is unsafe even if
        // the absolute peak is high. Check the strongest competing lobe.
        double competitor=0;
        for (int i=-search;i<=search;++i)
            if (std::abs(i-index)>.00045*rate)
                competitor=std::max(competitor,std::abs(at(i)));
        if (competitor>.88*peak) return {};
        // Resolve the peak on a sub-sample grid. A parabola through three
        // raw samples alone biases wideband delays towards integer samples.
        auto interpolate=[&](double offset) {
            constexpr int radius=12;
            double value=0;
            for (int j=-radius; j<=radius; ++j) {
                double x=pi*(j-offset);
                if (std::abs(x)<1.e-10) return sign*at(index+j);
                double w=.42+.5*std::cos(x/radius)+.08*std::cos(2*x/radius);
                value+=w*std::sin(x)/x*at(index+j);
            }
            return sign*value;
        };
        constexpr double step=.125;
        double frac=0, local=peak;
        for (int j=-4; j<=4; ++j) {
            double v=interpolate(j*step);
            if (v>local) { frac=j*step; local=v; }
        }
        const double l=interpolate(frac-step), r=interpolate(frac+step);
        if (2*local>l+r) frac+=.5*step*std::clamp((r-l)/(2*local-l-r),-1.,1.);
        const double shift=index+frac;
        if (std::abs(shift)>.020*rate+.15) return {};
        return {shift,std::min(1.,peak/denom),flip};
    }
};
} // namespace drum_detail

inline Phase drums(const float* guide,const float* follower,int samples,double rate) {
    if (!guide || !follower || !(rate>=8000 && rate<=384000) || samples<.12*rate) return {};
    const auto selected=drum_detail::attacks(follower,samples,rate);
    if (selected.size()<3) return {};
    drum_detail::Analysis analyse(rate);
    std::vector<drum_detail::Hit> hits;
    for (int i:selected) {
        auto hit=analyse.compare(guide,follower,samples,i);
        if (hit.strength>0) hits.push_back(hit);
    }
    if (hits.size()<3) return {};
    // Require a consensus on both polarity and timing. A second cluster of
    // similar strength indicates changing relationships and stays uncorrected.
    auto near=[rate](drum_detail::Hit a,drum_detail::Hit b) {
        return a.invert==b.invert && std::abs(a.shift-b.shift)<=rate*.00018;
    };
    double best=0,weight=0;
    drum_detail::Hit centre{};
    for (auto a:hits) {
        weight+=a.strength;
        double vote=0;
        for (auto b:hits) if (near(a,b)) vote+=b.strength;
        if (vote>best) {centre=a;best=vote;}
    }
    if (best<weight*.64) return {};
    std::vector<double> offsets;
    for (auto h:hits) if (near(h,centre)) offsets.push_back(h.shift);
    if (offsets.size()<3 || offsets.size()*3<selected.size() ||
        offsets.size()*2<=hits.size()) return {};
    std::sort(offsets.begin(),offsets.end());
    double median=.5*(offsets[(offsets.size()-1)/2]+offsets[offsets.size()/2]);
    const double agreement=best/weight;
    const double strength=best/offsets.size();
    if (strength<.12) return {};
    const double confidence=std::min(1.,.4*agreement+.35*std::min(1.,strength/.7)
                                         +.25*std::min(1.,offsets.size()/8.));
    if (confidence<.5) return {};
    return {float(std::clamp(median/rate,-.020,.020)),centre.invert,float(confidence)};
}
} // namespace ba
