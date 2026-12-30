#include "../Source/Drums.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>

namespace {
using Signal = std::vector<float>;
constexpr double tau=6.283185307179586;
constexpr int hits=9;
double start(int h) { return .100+h*.226+.008*std::sin(2.3*h); }
struct Track {
    Signal audio, body;
    Track(int rate, bool sample, double lag, bool unrelated=false) :
        audio(int(2.2*rate)),body(audio.size()) {
        // A changing live mic and a fixed replacement sample. No shared
        // audio or random draws. Only their onset schedule and the rough
        // tuning of the dominant body resonance are alike.
        static constexpr double jitterMs[hits]={0,.19,-.07,.14,-.21,.05,-.16,.11,-.04};
        for(int h=0; h<hits; ++h) {
            int at=int(std::round(rate*(start(h)+(sample?lag+.001*jitterMs[h]:0)
                                        +(unrelated?.063:0))));
            std::mt19937 rng(sample?541:809+h);
            auto noise=[&]{return rng()*(2./4294967296.)-1.;};
            double level=sample?.31:.53+.17*noise();
            double pitch=sample?199:194+2*noise();
            double ring=sample?407:326+8*noise();
            double prev=0;
            for(int i=0;i<rate*.14;++i) {
                double t=double(i)/rate, rnd=noise();
                double thump=std::sin(tau*(pitch*t+(sample?.044:.069)*(1-std::exp(-t*180))))
                             *std::exp(-t*(sample?31:47));
                double partial=std::sin(tau*ring*t)*std::exp(-t*76);
                double crack=rnd*std::exp(-t*(sample?490:870));
                double wires=(rnd-prev)*std::exp(-t*(sample?23:35));prev=rnd;
                body[at+i]=float(level*thump);
                audio[at+i]=float(level*(thump+.26*partial+.6*crack+(sample?.61:.56)*wires));
            }
        }
    }
    void flip(){for(auto& x:audio)x=-x;for(auto& x:body)x=-x;}
};
ba::Phase estimate(const Track& a,const Track& b,int rate) {
    return ba::drums(a.audio.data(),b.audio.data(),int(a.audio.size()),rate);
}
// Independent energy check. Test the actual sign and shift on the
// first ~3 cycles of the known clean low-frequency bodies under the noise.
double reinforcement(const Track& a,const Track& b,int rate,ba::Phase phase) {
    double power=0,cross=0;
    int advance=int(std::round(phase.advance*rate));
    if(std::abs(advance)>.021*rate)return -1;
    for(int h=0;h<hits;++h) {
        int i0=int(start(h)*rate);
        for(int i=i0;i<i0+.015*rate;++i) {
            double x=a.body[i],y=(phase.invert?-1.:1.)*b.body[i+advance];
            power+=x*x+y*y;cross+=2*x*y;
        }
    }
    return cross/power;
}
} // namespace

int main() {
    int total=0,matched=0,good=0,unsafe=0;
    double worst=0,weakest=1;
    for(int rate:{44100,48000,96000,192000}) {
        Track guide(rate,false,0);
        for(double lag:{0.,.00335,-.00214}) {
            Track layer(rate,true,lag);
            auto baseline=estimate(guide,layer,rate);
            // Inverting either side must toggle only the polarity decision.
            for(int pass=0;pass<4;++pass) {
                if(pass==1 || pass==3)layer.flip();
                if(pass==2)guide.flip();
                auto p=pass==0?baseline:estimate(guide,layer,rate);
                ++total;
                if(p.confidence>0 && std::isfinite(p.advance)) {
                    ++matched;
                    double err=std::abs(p.advance-lag);
                    double body=reinforcement(guide,layer,rate,p);
                    worst=std::max(worst,err);weakest=std::min(weakest,body);
                    if(p.invert==bool(pass%2) && err<.00055 &&
                       std::abs(p.advance-baseline.advance)<.1/rate && body>.56)++good;
                    else std::printf("Unexpected alignment at %d Hz, offset %.3f ms, pass %d, shift %.3f ms, flip %d, body %.3f\n",
                        rate,lag*1.e3,pass,p.advance*1.e3,int(p.invert),body);
                }
            }
            guide.flip();
        }
        auto unrelated=Track(rate,true,0,true);
        if(estimate(guide,unrelated,rate).confidence>0)++unsafe;
        std::mt19937 random(113);
        for(auto& x:unrelated.audio) x=float(.025*(random()*(2./4294967296.)-1.));
        if(estimate(guide,unrelated,rate).confidence>0)++unsafe;
    }
    std::printf("Snare layers: matched %d/%d, passed timing, polarity and reinforcement %d/%d, unrelated matches %d/8.\n",
                matched,total,good,total,unsafe);
    if(matched)std::printf("Worst onset error %.3f ms, minimum normalized body reinforcement %.3f.\n",1.e3*worst,weakest);
    return (good==total && !unsafe)?EXIT_SUCCESS:EXIT_FAILURE;
}
