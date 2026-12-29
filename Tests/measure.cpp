#include "../Source/Clip.h"
#include <array>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <vector>
#include <random>
using namespace ba;
static auto discard = [](Peaks){};
static void require(bool ok, const char* name) {
    if (!ok) { std::fprintf(stderr, "Failed %s\n",name); std::exit(1); }
}

void verify(int rate, int count) {
    Clip a, b;
    a.prepare(rate); b.prepare(rate);
    std::mt19937 r(778);
    constexpr int length = 32644;
    std::vector<float> source[2], output[2], copy[2];
    for (int c = 0; c < count; ++c) {
        for (int i = 0; i < length; i++) source[c].push_back(std::uniform_real_distribution<float>(-.08f,.08f)(r));
        output[c].resize(length); copy[c].resize(length);
    }
    for (int mode = 0; mode < 5; ++mode) {
        a.reset(); b.reset();
        int calls = 0;
        for (int c = 0; c < count; ++c) {
            if (mode == 2) for (auto& x : source[c]) x *= 70;
            output[c] = copy[c] = source[c];
        }
        for (int k = 0; k < length; ) {
            float* x[]{output[0].data()+k, count==2 ? output[1].data()+k : nullptr};
            float* y[]{copy[0].data()+k, count==2 ? copy[1].data()+k : nullptr};
            int sizes[]{1,7,17,32,64,128,257,1024,4096};
            int n = std::min(length-k, sizes[r()%9]);
            Controls p = mode <= 1 ? Controls{-6,float(mode),0} : Controls{-float(r()%49),float(r()%2),float(int(r()%37)-18)};
            a.run<true>(x,count,n,p,mode == 2,[&](Peaks f) {
                require(std::isfinite(f.input) && std::isfinite(f.output),"meter");
                ++calls;
            });
            b.run<false>(y,count,n,p,mode == 2,discard);
            k+=n;
        }
        require(calls == length,"meter count");
        for (int c = 0; c < count; ++c)
            for (int i = 0; i < length; ++i) {
                auto v = output[c][i];
                require(std::isfinite(v) && v == copy[c][i],"meter isolation");
                if (mode <= 2) require(v == (i < latency ? 0 : source[c][i-latency]),"delayed bypass / quiet null");
            }
    }
    float x[512]{}, y[512]{}; float* data[]{x,y};
    for (bool soft: {false,true}) {
        a.reset();
        std::fill_n(x,512,.5f);
        a.run<true>(data,count,512,{-12,float(soft),0},false,discard);
        require(std::abs(x[511]-gain(-12))<2.e-6f,"DC shape");
        if (count==2) for (float v:y) require(v==0,"crosstalk");
        for (auto& v : x) v=0;
        a.run<false>(data,count,512,{-12,float(soft),0},false,discard);
        require(x[511]==0,"silence");
    }
}
int main(int argc,char** argv) {
    if (argc == 5) {
        Clip c; c.prepare(std::atoi(argv[1]));
        Controls p{float(std::atof(argv[2])),float(std::atof(argv[3])),float(std::atof(argv[4]))};
        float input[127], *x=input;
        while (auto n=std::fread(input,sizeof(float),127,stdin)) {
            c.run<false>(&x,1,int(n),p,false,discard);
            if (std::fwrite(input,sizeof(float),n,stdout)!=n) return 1;
        }
        return std::ferror(stdin)!=0;
    }
    for (int rate: {44100,48000,88200,96000,176400,192000})
        for (int count: {1,2}) verify(rate,count);
    std::puts("Passed quiet null, bypass, automation, metering, stereo isolation, DC and silence at six rates");
    std::puts("instances,channels,soft,percent_of_one_core");
    for (int instances: {1,10,24,40}) for (int s: {0,1}) {
        int count = instances==1 ? 2 : 1;
        std::vector<Clip> engines(instances);
        for (auto& c:engines) c.prepare(48000);
        float original[128],a[128],b[128], *data[]{a,b};
        for (int i=0;i<128;i++) original[i]=.72f*std::sin(i*.24543693f);
        double check=0;
        auto begin=std::chrono::steady_clock::now();
        for (int n=0;n<375;++n) for(auto& c:engines) {
            std::copy_n(original,128,a);
            if (count==2) std::copy_n(original,128,b);
            c.run<false>(data,count,128,{-6,float(s),0},false,discard);
            check += a[n%128];
        }
        double cpu=std::chrono::duration<double>(std::chrono::steady_clock::now()-begin).count()*100;
        require(std::isfinite(check),"cpu");
        std::printf("%d,%d,%d,%.4f\n",instances,count,s,cpu);
    }
}
