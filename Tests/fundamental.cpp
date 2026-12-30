#include "../Source/Drums.h"
#include "../Source/Player.h"
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>

namespace {
constexpr double tau=6.283185307179586;
constexpr int hits=6;
using Audio=std::vector<float>;
int onset(int h,int sr) { return int((.095+.203*h+.008*std::sin(h*2.57))*sr); }

// Aligned stick attacks can mask cancellation in the slower shell resonance.
// Vary the mic pitch per strike and give the two sounds different partials.
// Some fixtures share a leading crack, others have independent transients.
Audio make(int sr,double hz,double degrees,bool layer,bool shared) {
    Audio x(int(1.42*sr));
    for(int h=0;h<hits;++h) {
        std::mt19937 noise(layer?635:900+h),attack(711+h);
        auto rnd=[](std::mt19937& r){return r()*(2./4294967296.)-1.;};
        double f=hz+(layer?.6:1.1*std::sin(h*1.7)),prev=0;
        for(int i=0;i<sr*.160;++i) {
            double t=double(i)/sr,n=rnd(noise);
            double crack=(shared?rnd(attack):n)*std::exp(-t*500.);
            double wires=(n-prev)*std::exp(-t*41.);prev=n;
            double partial=std::sin(tau*t*(layer?524:411))*std::exp(-t*80.);
            double phase=tau*(t*f+.062*(1-std::exp(-t*120.))+(layer?degrees/360.:0.));
            double ring=std::sin(phase)*(1-std::exp(-t*245.))*std::exp(-t*(layer?29:24));
            x[onset(h,sr)+i]=float(.51*crack+.084*wires+.19*partial+.36*ring);
        }
    }
    return x;
}

Audio render(Audio x,int sr,ba::Phase phase,float amount=1.f,bool bypass=false) {
    ba::Plan plan;plan.phase=phase;
    ba::Player player;player.prepare(sr,false);
    for(int k=0;k<int(x.size());k+=127) {
        auto p=x.data()+k;
        player.run(&p,1,std::min(127,int(x.size())-k),plan,k,true,amount,bypass);
    }
    x.erase(x.begin(),x.begin()+player.latency);
    return x;
}

// Isolate the active all-pass from the fractional-delay interpolator.
// A unit impulse has magnitude 1 at every frequency.
bool unity(ba::Phase p,int sr) {
    p.advance=0;p.invert=false;
    Audio impulse(sr/2);impulse[sr/10]=1;
    auto response=render(impulse,sr,p);
    if(response[sr/10]==1.f)return false;
    for(double hz:{30.,80.,164.,225.,450.,1000.,7000.,15000.}) {
        auto step=std::polar(1.,tau*hz/sr);
        std::complex<double> z{1,0},sum{};
        for(float sample:response){sum+=double(sample)*z;z*=step;}
        if(!(std::abs(20*std::log10(std::abs(sum)))<.02))return false;
    }
    return true;
}

// Measure the actual rendered sum, after latency compensation. Project the
// body of each strike onto the known fundamental using an independent Hann
// analysis, excluding the attack. Sum powers across hits, not complex phases.
bool run(int sr,double hz,double degrees,bool shared,bool copy=false) {
    auto a=make(sr,hz,0,false,shared);
    auto b=copy?a:make(sr,hz,degrees,true,shared);
    auto p=ba::drums(a.data(),b.data(),int(b.size()),sr);
    auto y=render(b,sr,p);
    double dry=0,wet=0,solo=0,processed=0,guide=0,crackIn=0,crackOut=0;
    for(int h=0;h<hits;++h) {
        // Separate diagnostic for the bright attack. First differences
        // emphasize high frequencies. Include a few ms before onset too.
        for(int k=onset(h,sr)-int(.003*sr);k<onset(h,sr)+int(.005*sr);++k) {
            double ref=a[k]-a[k-1],in=ref+b[k]-b[k-1],out=ref+y[k]-y[k-1];
            crackIn+=in*in;crackOut+=out*out;
        }
        std::complex<double> x0{},x1{},x2{};
        int count=int(.055*sr),first=onset(h,sr)+int(.006*sr);
        for(int k=0;k<count;++k) {
            auto z=std::polar(.5-.5*std::cos(tau*k/(count-1)),tau*hz*k/sr);
            x0+=z*double(a[first+k]);
            x1+=z*double(b[first+k]);
            x2+=z*double(y[first+k]);
        }
        dry+=std::norm(x0+x1); wet+=std::norm(x0+x2);
        guide+=std::norm(x0); solo+=std::norm(x1); processed+=std::norm(x2);
    }
    double recovery=10*std::log10(wet/dry);
    double level=10*std::log10(processed/solo);
    double interaction=10*std::log10(wet/(guide+processed));
    double attack=10*std::log10(crackOut/crackIn);
    bool transparent=true;
    if(shared && !copy) {
        auto original=render(b,sr,p,0.f),bypassed=render(b,sr,p,1.f,true);
        transparent=p.poleHz>0 && unity(p,sr) && original==bypassed &&
                    std::equal(original.begin(),original.end(),b.begin());
    }
    // Require constructive summation without gaining up the layer.
    bool pass=transparent && (!shared || attack>=-1.) && std::abs(level)<1.25 && interaction>1 &&
        (degrees==0 ? std::abs(recovery)<.2 : recovery>1.);
    std::printf("%d Hz rate, %.0f Hz body at %+.0f deg (%s): advance %+.3f ms, flip %d, pole %.1f Hz, sum change %+.2f dB, solo change %+.2f dB, interaction %+.2f dB, attack %+.2f dB  %s\n",
        sr,hz,degrees,copy?"copy":shared?"shared crack":"different crack",1000*p.advance,
        int(p.invert),double(p.poleHz),recovery,level,interaction,attack,pass?"PASS":"FAIL");
    return pass;
}
} // namespace

int main() {
    int failed=0;
    for(int sr:{44100,48000,96000,192000}) {
        failed+=!run(sr,164,92,true);
        failed+=!run(sr,201,-120,false);
        failed+=!run(sr,225,175,true);
        failed+=!run(sr,248,130,false);
        failed+=!run(sr,202,0,false);
        failed+=!run(sr,191,0,true,true);
    }
    std::printf("Fundamental summation: %d/24 passed.\n",24-failed);
    return failed?EXIT_FAILURE:EXIT_SUCCESS;
}
