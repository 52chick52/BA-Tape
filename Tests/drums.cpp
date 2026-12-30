#include "../Source/Drums.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>

namespace {
using Samples=std::vector<float>;
constexpr double pi=3.14159265358979323846;
void test(bool pass,const char* label) {
    if (!pass) {std::fprintf(stderr,"Drums check failed - %s\n",label); std::exit(1);}
}
Samples impulses(int rate,double duration,int seed) {
    Samples x(int(duration*rate));
    std::mt19937 rng(seed);
    std::uniform_real_distribution<double> noise(-1.,1.);
    for (double start=.065;start<duration-.04;start+=.169+.026*noise(rng)) {
        auto level=.4+.25*noise(rng);
        for (int i=0;i<.065*rate && int(start*rate)+i<int(x.size());i++) {
            double t=double(i)/rate;
            x[int(start*rate)+i] += float(level*(std::exp(-160*t)*noise(rng)
                +.5*std::sin(2*pi*(160*t+1.1*t*t))*std::exp(-65*t)));
        }
    }
    return x;
}
// Use a separate Hamming-windowed sinc to form sub-sample ground truth.
Samples shifted(const Samples& source,double delay,double level=1.) {
    const int part=int(std::round(delay));
    const double fraction=delay-part;
    Samples result(source.size());
    const int n=int(source.size());
    const int half=fraction==0 ? 0 : 20;
    for (int k=-half;k<=half;++k) {
        double a=pi*(k-fraction);
        float tap=float(level*(a==0?1.:std::sin(a)/a)*(.54+.46*std::cos(pi*k/(half+1))));
        for (int i=std::max(0,k+part);i<std::min(n,n+k+part);++i)
            result[i]+=source[i-part-k]*tap;
    }
    return result;
}
ba::Phase run(const Samples& a,const Samples& b,int sr) {
    test(a.size()==b.size(),"length");
    return ba::drums(a.data(),b.data(),int(a.size()),sr);
}
double worst=0;
void expect(const Samples& a,const Samples& b,int rate,double samples,bool flip,double tolerance) {
    auto r=run(a,b,rate);
    double error=std::abs(samples-r.advance*rate);
    std::printf("sr %d expected %8.3f estimated %8.3f flip %d confidence %.3f\n",
                rate,samples,r.advance*rate,int(r.invert),r.confidence);
    test(r.confidence>=.5 && r.invert==flip && error<tolerance,"lag or polarity");
    if (tolerance<.2) worst=std::max(worst,error);
}
} // namespace

int main() {
    for (int sr:{44100,48000,88200,96000,176400,192000}) {
        const auto x=impulses(sr,2.,43);
        for (double d:{.002*sr+.29,-.006*sr-.39,0.,.020*sr,-.020*sr}) {
            bool flip=d<=0;
            expect(x,shifted(x,d,flip?-.33:.71),sr,d,flip,.01);
        }
    }
    constexpr int sr=48000;
    const auto x=impulses(sr,3.,1);
    const auto z=impulses(sr,3.,294);
    Samples y=shifted(x,213.25,-.75),a=x;
    std::mt19937 rng(71);
    std::uniform_real_distribution<float> noise(-1.f,1.f);
    for (int i=0;i<int(x.size());i++) {
        // A filtered guide with unrelated drum hits and a reflected path.
        if (i>0 && i+1<int(x.size())) a[i]=.45f*x[i]+.275f*(x[i-1]+x[i+1]);
        a[i]+=z[i]*.62f+.014f*noise(rng);
        if (i>168) a[i]+=.19f*x[i-169];
        y[i]+=.024f*noise(rng);
    }
    expect(a,y,sr,213.25,true,.3);
    // A bass-heavy transient with a quiet broadband beater.
    Samples kick(sr*3);
    for(int pulse=0;pulse<13;++pulse) {
        for(int i=0;i<8000;++i) {
            double t=double(i)/sr;
            kick[pulse*10000+5000+i]=float(.8*(std::sin(2*pi*(52*t-.85*std::exp(-50*t)))*
                std::exp(-34*t)+.05*noise(rng)*std::exp(-160*t)));
        }
    }
    auto close=shifted(kick,-180.39,-.6);
    for(auto& s:kick) s+=.004f*noise(rng);
    expect(kick,close,sr,-180.39,true,.3);
    test(!run(x,z,sr).confidence,"unrelated tracks");
    test(!run(x,Samples(x.size()),sr).confidence,"silent follower");
    test(!run(Samples(x.size()),x,sr).confidence,"silent guide");
    test(!run(x,shifted(x,.021*sr),sr).confidence,"out of bounds");
    Samples one(x.size()); one[14000]=.9f;
    test(!run(one,one,sr).confidence,"single click");
    Samples tone(x.size());
    for (int i=0;i<int(tone.size());i++) tone[i]=float(.3*std::sin(2*pi*180*i/sr));
    test(!run(tone,shifted(tone,123),sr).confidence,"sustained sine");
    Samples clicks(sr*2),moving(sr*2),alternating(sr*2);
    for (int i=0;i<12;i++) {
        int at=i*7200+5000;
        clicks[at]=.7f;
        moving[at+(i%2? 35:233)]=.7f;
        alternating[at-42]=i%2?.7f:-.7f;
    }
    expect(clicks,shifted(clicks,154.,-1.),sr,154.,true,.001);
    test(!run(clicks,moving,sr).confidence,"two competing timing offsets");
    test(!run(clicks,alternating,sr).confidence,"alternating polarities");
    auto echo=shifted(clicks,-240);
    for(size_t i=0;i<echo.size();++i) echo[i]+=clicks[i];
    test(!run(echo,clicks,sr).confidence,"two equally strong paths");
    test(!ba::drums(nullptr,x.data(),sr,sr).confidence,"missing input");
    auto longTake=impulses(sr,10.,5),late=shifted(longTake,101);
    auto begin=std::chrono::steady_clock::now();
    expect(longTake,late,sr,101,false,.05);
    double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
    std::printf("Drums passed. Largest clean offset error %.4f samples. 10 s pair at 48 kHz analyzed in %.2f ms.\n",worst,ms);
}
