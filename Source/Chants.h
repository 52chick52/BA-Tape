#pragma once
#include "Types.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace ba {
namespace chant_detail {

// The recognizer only runs on a finished capture. A pair of voices can have
// different pitches and polarity, so compare their syllable envelopes, not cycles.
struct Frame {
    float amp = 0, highs = 0, lows = 0;
};
struct Attack {
    int center;
    float seconds, weight, brightness, body;
};
struct Take {
    std::vector<Frame> env;
    std::vector<Attack> attacks;
    float strength = 0;
    Frame at(int i) const {
        return i<0 || i>=int(env.size()) ? Frame{} : env[std::size_t(i)];
    }
};

inline Take extract(const float* in,int samples,double rate,int hop) {
    Take a;
    const int n = samples / hop;
    a.env.resize(std::size_t(n));
    auto pole = [rate](double f){return float(1.0-std::exp(-6.28318530718*f/rate));};
    const float a1=pole(65),a2=pole(510),a3=pole(1680);
    float dc=0, low=0, upper=0, peak=0;
    for(int j=0;j<n;++j) {
        Frame v;
        for(int i=0;i<hop;++i) {
            auto x=in[j*hop+i];
            if(!std::isfinite(x))return {};
            dc+=a1*(x-dc);
            float z=x-dc;
            low+=a2*(z-low);
            upper+=a3*(z-upper);
            v.amp+=z*z;
            v.highs+=(z-upper)*(z-upper);
            v.lows+=low*low;
        }
        a.env[std::size_t(j)]=v;
        peak=std::max(peak,v.amp);
    }
    if(peak < 1.e-8f*hop || !std::isfinite(peak))return {};
    // Normalize channels independently. Mean-square smoothing over ~20 ms
    // rejects individual pitch cycles while retaining the consonant envelope.
    auto power=a.env;
    for(int j=0;j<n;++j) {
        Frame v;
        for(int k=std::max(0,j-2);k<=std::min(j+2,n-1);++k) {
            float w=(3-std::abs(k-j))/(9.f*peak);
            v.amp+=w*power[std::size_t(k)].amp;
            v.lows+=w*power[std::size_t(k)].lows;
            v.highs+=w*power[std::size_t(k)].highs;
        }
        a.env[std::size_t(j)]={std::sqrt(v.amp),std::sqrt(v.highs),std::sqrt(v.lows)};
    }
    auto mean = [&](int j,int length){
        Frame f;
        for(int i=0;i<length;++i) {
            auto t=a.at(j+i);
            f.amp+=t.amp; f.highs+=t.highs; f.lows+=t.lows;
        }
        return Frame{f.amp/length,f.highs/length,f.lows/length};
    };
    std::vector<Attack> candidates;
    std::vector<float> onset(std::size_t(n), 0.f);
    for(int j=0;j<n-7;++j) {
        auto pre=mean(j-7,6),post=mean(j+1,6);
        auto rise=[](float x,float y){
            if(y<.014f || y<=1.38f*x) return 0.f;
            return (y-x)/(y+x+.012f)*std::sqrt(y-x);
        };
        onset[std::size_t(j)]=std::max(rise(pre.amp,post.amp),
            std::max(.82f*rise(pre.highs,post.highs),.67f*rise(pre.lows,post.lows)));
    }
    const float highest=*std::max_element(onset.begin(),onset.end());
    for(int j=0;j<n-7;++j) {
        float v=onset[std::size_t(j)];
        if(v<std::max(.087f,.153f*highest) ||
           (j>0 && v<=onset[std::size_t(j-1)]) || v<onset[std::size_t(j+1)])continue;
        auto post=mean(j+1,9);
        // Anchor at the beginning of the energy ramp, not its maximum.
        float base=mean(j-8,4).amp;
        float target=base+.22f*std::max(0.f,post.amp-base);
        int k=j;
        while(k>0 && k>j-6 && a.at(k-1).amp>=target)--k;
        while(k<j+5 && a.at(k).amp<target)++k;
        float diff=a.at(k).amp-a.at(k-1).amp;
        float frac=diff>1.e-6f ? std::clamp((target-a.at(k-1).amp)/diff,0.f,1.f) : .5f;
        float sec=float(std::max(0.f,k-.5f+frac)*hop/rate);
        auto level=std::max(.001f,post.amp);
        candidates.push_back({k,sec,v,post.highs/level,post.lows/level});
    }
    // Suppress multiple peaks on a single consonant.
    std::sort(candidates.begin(),candidates.end(),[](Attack x,Attack y){return x.weight>y.weight;});
    std::vector<unsigned char> busy(std::size_t(n),0);
    for(auto t:candidates) {
        if(busy[std::size_t(t.center)])continue;
        for(int j=std::max(0,t.center-24);j<=std::min(n-1,t.center+24);++j)busy[std::size_t(j)]=1;
        t.weight=std::sqrt(t.weight/highest);
        a.attacks.push_back(t);
        a.strength+=t.weight;
    }
    std::sort(a.attacks.begin(),a.attacks.end(),[](Attack x,Attack y){return x.center<y.center;});
    return a;
}

// Compare normalized level contours during the attack and early body.
inline float similarity(const Take& a,const Attack& x,const Take& b,const Attack& y) {
    double sx=0,sy=0,xx=0,yy=0,xy=0;
    constexpr int count=45;
    for(int k=-12;k<count-12;++k) {
        double u=a.at(x.center+k).amp,v=b.at(y.center+k).amp;
        sx+=u;sy+=v;xx+=u*u;yy+=v*v;xy+=u*v;
    }
    const double vx=xx-sx*sx/count,vy=yy-sy*sy/count;
    if(vx<1.e-7 || vy<1.e-7)return 0.f;
    float corr=float((xy-sx*sy/count)/std::sqrt(vx*vy));
    float colour=std::abs(x.brightness-y.brightness)+std::abs(x.body-y.body);
    float weight=std::abs(x.weight-y.weight);
    return .74f*std::clamp(corr,0.f,1.f)+.16f*std::max(0.f,1.f-colour)+.10f*(1.f-weight);
}
// When different voices have very different vowels, their internal peaks
// need not resemble each other. Find isolated words after a clear rest.
// Require both tracks to show a consistent sequence of such boundaries.
struct Word {
    float at, length;
};
inline std::vector<Word> boundaries(const Take& take,float seconds) {
    std::vector<float> levels;
    for(auto frame:take.env)levels.push_back(frame.amp);
    auto q=levels.begin()+levels.size()/10;
    std::nth_element(levels.begin(),q,levels.end());
    float floor=*q;
    if(floor>.035f)return {};
    float gate=std::max(.008f,4.5f*floor);
    std::vector<Word> result;
    int from=-1,last=-1;
    float peak=0;
    auto finish=[&] {
        if(from>=0 && (last-from)*seconds>.052 && peak>std::max(.10f,2*gate))
            result.push_back({from*seconds,(last-from+1)*seconds});
    };
    for(int i=0;i<int(take.env.size());++i) {
        auto v=take.env[size_t(i)].amp;
        if(v<gate)continue;
        if(from<0 || (i-last)*seconds>.100f) {
            finish();from=i;peak=0;
        }
        peak=std::max(peak,v);last=i;
    }
    finish();
    return result;
}
inline std::vector<Cue> separated(const Take& a,const Take& b,float dt) {
    auto x=boundaries(a,dt),y=boundaries(b,dt);
    if(x.size()<3 || y.size()<3)return {};
    // Avoid collapsing a continuous phrase to a single edit.
    if(2*(a.attacks.size()+b.attacks.size())>5*(x.size()+y.size()))return {};
    std::vector<Cue> out;
    size_t j=0;
    float lengths=0;
    for(auto w:x) {
        while(j<y.size() && y[j].at<w.at-.140f)++j;
        if(j==y.size())break;
        if(y[j].at>w.at+.140f)continue;
        float offset=y[j].at-w.at;
        if(std::abs(offset)>.14f)continue;
        float overlap=std::min(w.length,y[j].length)/std::max(w.length,y[j].length);
        if(overlap<.4f)continue;
        ++j;
        lengths+=overlap;
        out.push_back({w.at,offset,.55f+.40f*overlap});
    }
    if(out.size()<3 || out.size()<.9f*std::max(x.size(),y.size()) || lengths<.62f*out.size())return {};
    return out;
}

struct Match {
    int g, d;
    float advance, fit, weight, total;
    int parent;
};

} // chant_detail

// Seconds are relative to the overlapping capture. Positive advance means
// the dub is late. A sparse monotone chain can skip unmatched syllables.
inline std::vector<Cue> chants(const float* guide,const float* dub,int samples,double rate) {
    using namespace chant_detail;
    if(!guide || !dub || !(rate>=4000 && rate<=192000) || samples<.15*rate)return {};
    const int hop=int(std::round(rate*.004));
    auto a=extract(guide,samples,rate,hop), b=extract(dub,samples,rate,hop);
    if(a.attacks.empty() || b.attacks.empty())return {};
    auto words=separated(a,b,float(hop/rate));
    std::vector<Match> matches;
    float bestScore=0;
    int best=-1;
    // Match in time order. Only consider the local 280 ms band, with a
    // bounded penalty for changing lag. This preserves genuine local drift.
    int first=0;
    for(int i=0;i<int(a.attacks.size());++i) {
        auto x=a.attacks[std::size_t(i)];
        while(first<int(b.attacks.size()) && b.attacks[std::size_t(first)].seconds<x.seconds-.140f)++first;
        int prior=int(matches.size());
        for(int j=first;j<int(b.attacks.size());++j) {
            auto y=b.attacks[std::size_t(j)];
            float lag=y.seconds-x.seconds;
            if(lag>.140f)break;
            if(lag<-.140f)continue;
            float fit=similarity(a,x,b,y);
            if(fit<.64f)continue;
            float weight=.5f*(x.weight+y.weight);
            float gain=weight*(fit-.47f)-.32f*std::abs(lag);
            Match m{i,j,lag,fit,weight,gain,-1};
            for(int k=prior-1;k>=0;--k) {
                auto& pre=matches[std::size_t(k)];
                if(pre.d>=j)continue;
                float gap=x.seconds-a.attacks[std::size_t(pre.g)].seconds;
                float cost=std::min(.16f,2.4f*std::abs(lag-pre.advance))/(1.f+.6f*gap);
                if(pre.total+gain-cost>m.total) { m.parent=k; m.total=pre.total+gain-cost; }
            }
            matches.push_back(m);
            if(m.total>bestScore) {bestScore=m.total; best=int(matches.size())-1;}
        }
    }
    if(best<0)return words;
    float weight=0,quality=0;
    std::vector<Cue> result;
    for(int k=best;k>=0;k=matches[std::size_t(k)].parent) {
        const auto& m=matches[std::size_t(k)];
        auto& x=a.attacks[std::size_t(m.g)];
        weight+=m.weight;
        quality+=m.fit*m.weight;
        result.push_back({x.seconds,m.advance,m.fit});
    }
    float coverage=2.f*weight/(a.strength+b.strength);
    // Within a wide search window unrelated phrases may match by chance.
    // Accept sparse pairs only if their timing offsets cluster tightly.
    float meanLag=0, spread=0;
    for(auto& cue:result)meanLag+=cue.advance;
    meanLag/=float(result.size());
    for(auto& cue:result)spread+=(cue.advance-meanLag)*(cue.advance-meanLag);
    spread=std::sqrt(spread/float(result.size()));
    if(coverage<std::min(.90f,.685f+3.f*spread) || quality<weight*.73f)return words;
    if(!words.empty() && (quality<weight*.86f || coverage<.94f))return words;
    if(result.size()==1 && (a.attacks.size()!=1 || b.attacks.size()!=1 ||
                            quality<weight*.89f || result.front().time<.005f ||
                            result.front().time+result.front().advance<.005f))return {};
    std::reverse(result.begin(),result.end());
    return result;
}
} // namespace ba
