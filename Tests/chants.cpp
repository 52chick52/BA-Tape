#include "../Source/Chants.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <limits>
#include <vector>

namespace {
void verify(bool value, const char* what) {
    if (!value) { std::fprintf(stderr,"Chant test failed: %s\n",what); std::exit(1); }
}
using Signal=std::vector<float>;
struct Word {float t,lag;};

// Independent synthetic fricative and voiced bursts with different pitch,
// timbre, phase, vowel length, onset duration, level and polarity.
void speak(Signal& out, double rate, double start, int i, bool dub, int seed) {
    std::mt19937 rng(seed);
    auto random=[&]{return double(rng())*(2./4294967296.)-1.;};
    double freq=(dub?211:137)+17*(i%3);
    double length=.14+.023*(i%4)+.015*random();
    double rise=.011+.005*random(), gain=(dub?-.25:.73)*(1.+.3*random());
    for(int n=0; n<int(rate*length);++n) {
        int j=int(start*rate)+n;
        if(j<0 || j>=int(out.size()))continue;
        double t=n/rate;
        double env=std::min(1.,t/rise)*std::min(1.,(length-t)*17.);
        double phase=6.28318530718*freq*(t+.012*t*t)+seed;
        double source=.63*std::sin(phase)+.25*std::sin(2.*phase+1.)+
                      (dub?.2:.12)*std::sin(4.*phase+.47);
        double air=random()*(.045+1.4*std::exp(-t/.017));
        out[std::size_t(j)]+=float(gain*env*(source+air));
    }
}
void noise(Signal& out, int seed, float gain) {
    std::mt19937 rng(seed);
    for(auto& x:out)x+=float(double(rng())*(2./4294967296.)-1.)*gain;
}
void trial(double rate,const std::vector<Word>& words,int missing=-1) {
    Signal a(std::size_t(rate*(words.back().t+.7))), b(a.size());
    int i=0;
    for(auto& w:words) {
        speak(a,rate,w.t,i,false,107+i);
        if(i!=missing)speak(b,rate,w.t+w.lag,i,true,219+i);
        ++i;
    }
    noise(a,990,.003f);noise(b,719,.004f);
    auto marks=ba::chants(a.data(),b.data(),int(a.size()),rate);
    int matched=0;
    float error=0,worst=0, prev=-1;
    for(auto& m:marks) {
        verify(m.time>prev && m.confidence>0 && m.confidence<=1 && std::abs(m.advance)<=.14f,"cue bounds");
        prev=m.time;
        auto nearest=std::min_element(words.begin(),words.end(),[&](Word x,Word y){
            return std::abs(m.time-x.t)<std::abs(m.time-y.t);
        });
        auto e=std::abs(m.advance-nearest->lag);
        verify(std::abs(nearest->t-m.time)<.035f && int(nearest-words.begin())!=missing,"unpaired attack");
        error+=e;
        worst=std::max(worst,e);
        ++matched;
    }
    std::printf("%.0f Hz: %d/%d paired. Mean absolute lag error %.2f ms, worst %.2f ms.\n",
        rate,matched,int(words.size())-(missing>=0),matched?1000*error/matched:0,1000*worst);
    verify(matched==int(words.size())-int(missing>=0),"missed attack");
    verify(worst<.011f,"syllable alignment");
}
} // namespace
int main() {
    for(double rate:{8000.,9187.5,11025.,12000.}) {
        trial(rate,{{.25f,.059f},{.66f,-.046f},{1.02f,.086f},{1.51f,.018f},
                   {1.93f,-.025f},{2.44f,.037f},{2.82f,-.078f},{3.21f,.036f}});
        trial(rate,{{.22f,-.114f},{.68f,-.061f},{1.1f,-.036f},{1.5f,.024f},
                   {1.98f,.090f},{2.44f,.128f}},2);
        trial(rate,{{.41f,.071f}});
        Signal a(std::size_t(rate*4)), b(a.size());
        for(int i=0;i<8;++i)speak(a,rate,.2+i*.45,i,false,319+i);
        auto reject=[&]{return ba::chants(a.data(),b.data(),int(a.size()),rate).empty();};
        verify(reject(),"silent singer");
        noise(b,575,.1f);
        verify(reject(),"uncorrelated steady noise");
        std::fill(b.begin(),b.end(),0.f);
        for(int i=0;i<3;++i)speak(b,rate,.51+i*1.32,i,true,421+i);
        verify(reject(),"unrelated rhythm");
        std::fill(b.begin(),b.end(),0.f);
        for(int i=0;i<8;++i)speak(b,rate,.39+i*.45,i,true,421+i);
        verify(reject(),"offset over 140 ms");
        std::fill(b.begin(),b.end(),0.f);
        for(int i=0;i<8;++i)if(i!=2 && i!=5)speak(b,rate,.2+i*.45+(i%2 ? -.11 : .105),i,true,421+i);
        verify(reject(),"too many words missing at inconsistent offsets");
        b=a;b[3]=std::numeric_limits<float>::quiet_NaN();
        verify(reject(),"non-finite input");
        auto identical=ba::chants(a.data(),a.data(),int(a.size()),rate);
        verify(identical.size()==8,"identical inputs");
        for(auto m:identical)verify(m.advance==0,"identical take moved");
    }
    // Separated words: a soft initial consonant and very different vowels.
    // Do not align the loudest vowel when the consonants are in the same rhythm.
    {
        constexpr int sr=9600;
        Signal a(6*sr),b(6*sr);
        int offsets[]={48,-34,27,-16,67,42,-36,58};
        for(int j=0;j<8;++j) {
            for(int k=0;k<sr/3;++k) {
                double t=double(k)/sr;
                int i=sr/4+j*sr*2/3+k;
                a[i]=float((t<.015?.063:.65)*std::sin(914*t));
                b[i+int(offsets[j]*.001*sr)]=float((t<.10?.028:.75)*std::sin(1425*t));
            }
        }
        auto result=ba::chants(a.data(),b.data(),int(a.size()),sr);
        verify(result.size()==8,"different vowel envelopes");
        for(int i=0;i<8;++i)
            verify(std::abs(result[i].advance-offsets[i]*.001)<.012,"consonant time");
    }
    std::puts("Chants passed early/late, drift, omitted words, isolated attack, null and rejection tests.");
    return 0;
}
