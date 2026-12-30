#pragma once
#include "Types.h"
#include "Rotation.h"
#include <algorithm>
#include <cmath>
#include <array>
#include <vector>
#include <cstdint>
#include <mutex>
#include <atomic>

namespace ba {
constexpr int maxMoves=5400;
constexpr int duration(bool gang) {return gang ? 180 : 12;}
inline int delay(bool gang, double rate) {return int(std::round(rate*(gang?.160:.025)));}

struct Move {float at, advance;};
struct Plan {
    // Positions are in seconds on the project timeline, independent of sample rate.
    double origin=0, span=0;
    Phase phase{};
    int count=0, matched=0;
    float average=0;
    Move moves[maxMoves]{};
    bool valid() const {return count>0 || phase.confidence>0;}
    int find(double t) const {
        int lo=0,hi=count;
        while (lo<hi) {
            int m=(lo+hi)/2;
            if (moves[m].at<=t) lo=m+1; else hi=m;
        }
        return lo;
    }
};

// One audio-thread reader, serialized non-audio publishers. A capture or
// state recall cannot destroy a plan still being used by the render callback.
struct Plans {
    Plan data[3];
    std::atomic<int> current{0},reading{-1};
    mutable std::mutex edit;
    void publish(const Plan& map) {
        std::lock_guard<std::mutex> guard(edit);
        int j=0,active=current.load(),inUse=reading.load();
        while(j==active || j==inUse) ++j;
        data[j]=map; current.store(j);
    }
    Plan saved() const {
        std::lock_guard<std::mutex> guard(edit);
        return data[current.load()];
    }
    const Plan* take() {
        for (int n=0;n<3;++n) {
            int i=current.load();
            reading.store(i);
            if (current.load()==i) return &data[i];
        }
        reading.store(-1);return nullptr;
    }
    void release(){reading.store(-1);}
};

// Choose an edit near a syllable boundary. Prefer gaps with little energy
// and similar audio on both sides. Read heads then run at unit speed.
inline Plan buildPlan(const std::vector<Cue>& cues,const float* signal,int samples,double rate,double origin) {
    Plan p;
    p.origin=origin; p.span=samples/rate;
    const auto value=[&](int i){return i<0||i>=samples?0.f:signal[i];};
    float old=0,prev=-1;
    auto add=[&](float next,float lo,float hi,float goal) {
        if (p.count>=maxMoves) return;
        lo=std::max(lo,p.count ? p.moves[p.count-1].at+.017f : 0.f);
        hi=std::min(hi,float(p.span)-.018f);
        float best=lo;
        int pieces=0;
        double minCost=1.e100;
        // A backwards jump can be wider than the entire pause. In that
        // case repeat short pieces of quiet room tone inside the pause
        // instead of crossing back into the tail of the previous word.
        // Prefer one edit unless splitting is substantially quieter.
        float back=std::max(0.f,old-next);
        int maxParts=std::min({6,1+int(back/.032f),maxMoves-p.count});
        for(int parts=1;parts<=maxParts;++parts) {
            float step=back/parts, extra=step*(parts-1);
            float begin=lo;
            if(parts>1 && prev>=0 && p.count)
                begin=std::max({prev+.046f+step,lo-extra,p.moves[p.count-1].at+.017f});
            if(hi<begin) continue;
            const int a=int(std::round(old*rate)), b=int(std::round((parts==1?next:old-step)*rate));
            for(float t=begin;t<=hi;t+=.002f) {
                if(t+extra>p.span-.018) break;
                double score=0;
                int j=int(t*rate);
                for(int k=-int(.004*rate);k<int(.020*rate);k+=3) {
                    double x=value(j+a+k),y=value(j+b+k);
                    score+=.24*(x*x+y*y)+(x-y)*(x-y);
                }
                auto dist=t+extra-goal;
                double cost=(1.e-10+score)*(1+85*dist*dist)*parts*parts;
                if(cost<minCost){minCost=cost;best=t;pieces=parts;}
            }
            if(minCost<2.e-10) break;
        }
        if(!pieces) return;
        for(int i=0;i<pieces;++i)
            p.moves[p.count++]={best+i*back/pieces, i+1==pieces ? next : old-(i+1)*back/pieces};
        old=next;
    };
    for(const auto& c:cues) {
        if(p.count>=maxMoves-2) break;
        float t=c.time, next=std::clamp(c.advance,-.14f,.14f);
        if (!std::isfinite(t)||!std::isfinite(next)||t<0||t>=p.span||t<=prev||c.confidence<=0) continue;
        if (prev>=0 && t-prev>.88f && old!=0) add(0,prev+.4f,prev+.68f,prev+.54f);
        // Both heads must leave the previous attack intact, and catch the next
        // one only once. Avoid forcing a splice if the usable gap is too short.
        if (p.count && std::abs(next-old)<.002f) next=old;
        if (!p.count || old!=next) {
            float end=t+std::min(0.f,next-old)-.021f;
            float begin=std::max(t-.24f,prev+.046f+std::max(0.f,old-next));
            if(prev<0 && end<0) end=0;
            int before=p.count;
            add(next,begin,end,t-.06f);
            if(before==p.count) continue;
        }
        ++p.matched;p.average+=std::abs(next);prev=t;
    }
    if (p.matched) {
        p.average/=p.matched;
        if (old!=0) {
            auto hi=std::min(float(p.span)-.018f,prev+.67f);
            add(0,std::min(hi,prev+.39f),hi,prev+.54f);
        }
    }
    return p;
}

struct Tap {
    int distance=0;
    float sign=1,coeff[16]{};
    bool fractional=false;
    Rotation rot;
    Rotation::State channel[2]{};
    float output(const float* ring,int write,int mask,int c) {
        auto x=read(ring,write,mask);
        return rot.hz>0 ? channel[c].step(rot,x) : x;
    }
    void set(float samples, bool invert, int latency, bool precise) {
        sign=invert?-1.f:1.f;
        int ip=int(std::round(samples));
        distance=latency-ip;
        double fraction=samples-ip;
        fractional=precise && std::abs(fraction)>.0001;
        if (!fractional) return;
        double sum=0;
        constexpr double pi=3.14159265358979323846;
        for (int j=0;j<16;++j) {
            double x=pi*(j-7-fraction);
            double w=.42+.5*std::cos(x/8.)+.08*std::cos(x/4.);
            sum+=coeff[j]=float(w*std::sin(x)/x);
        }
        for (auto& v:coeff) v/=float(sum);
    }
    float read(const float* ring,int write,int mask) const {
        int i=write-distance;
        if(!fractional) return sign*ring[i & mask];
        float s=0;
        for(int j=0;j<16;++j) s+=coeff[j]*ring[(i+j-7)&mask];
        return s*sign;
    }
};

struct Player {
    double rate=48000;
    int latency=0, mask=0, write=0, fade=0, len=0;
    float requested=0;
    bool first=true, vocal=false;
    Tap tap, previous;
    std::vector<float> ring[2];
    void prepare(double sr,bool gang) {
        rate=sr;vocal=gang;latency=delay(vocal,sr);
        int n=1;while(n<2*latency+32)n*=2;
        mask=n-1;
        for(auto& r:ring) r.assign(n,0);
        len=int(rate*.012);reset();
    }
    void reset() {
        for(auto& r:ring) std::fill(r.begin(),r.end(),0);
        first=true;fade=0;write=0;
    }
    void set(float seconds,bool inv,float pole=0) {
        float samples=seconds*float(rate);
        if (first || (fade==0 && (requested!=samples || (tap.sign<0)!=inv || tap.rot.hz!=pole))) {
            previous=tap;
            requested=samples;
            tap.set(samples,inv,latency,!vocal);
            tap.rot.prepare(rate,pole);
            for(auto& channel:tap.channel) channel={};
            fade=first?0:len;
            first=false;
        }
    }
    // time is the host sample index of the input block, not the delayed output.
    void run(float* const* buf,int nc,int n,const Plan& p,int64_t time,bool haveTime,float amount,bool bypass=false) {
        if (n<=0||nc<1||nc>2||!mask) return;
        const bool mapped=vocal && haveTime && p.count>0 && amount>0;
        const double t0=(time-latency)/rate-p.origin;
        int next=mapped?p.find(t0):0;
        auto target=[&](double t) {
            float a=0;bool inv=false;
            if (!vocal && amount>0) {
                if(p.phase.confidence>0) a=p.phase.advance;
                inv=p.phase.invert;
            }
            if(mapped && next>0 && t<p.span) a=p.moves[next-1].advance*amount;
            set(a,inv,!vocal && amount>0 && p.phase.confidence>0 ? p.phase.poleHz : 0);
        };
        target(t0);
        int transition=n;
        auto schedule=[&] {
            transition=n;
            if(mapped) {
                double dt=((next<p.count?p.moves[next].at:p.span)-t0)*rate;
                if(dt>=0&&dt<n)transition=int(std::ceil(dt));
            }
        };
        schedule();
        for(int i=0;i<n;i++) {
            if(i==transition){
                if(next<p.count) ++next;
                target(t0+i/rate);
                schedule();
            }
            float f=0;
            if(fade>0) {
                float x=float(fade)/len;f=x*x*(3-2*x);
            }
            for(int c=0;c<nc;c++){
                auto* r=ring[c].data();r[write]=buf[c][i];
                float v=bypass?r[(write-latency)&mask]:tap.output(r,write,mask,c);
                if(!bypass&&fade) v+=f*(previous.output(r,write,mask,c)-v);
                buf[c][i]=v;
            }
            if(fade && !--fade) target(t0+i/rate);
            write=(write+1)&mask;
        }
    }
};
}
