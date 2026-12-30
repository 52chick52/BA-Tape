#include "../Source/Player.h"
#include <cstdio>
#include <cstdlib>
#include <ctime>

namespace {
using Samples=std::vector<float>;
constexpr double tau=6.283185307179586477;
void check(bool yes,const char* label) {
    if (!yes) { std::fprintf(stderr,"Player failed - %s\n",label); std::exit(1); }
}
void render(ba::Player& player,const ba::Plan& plan,Samples& x,int block,
            float amount=1,bool bypass=false,bool position=true,Samples* right=nullptr) {
    for(int i=0;i<int(x.size());i+=block) {
        float* data[2]={x.data()+i,right?right->data()+i:nullptr};
        int n=std::min(block,int(x.size())-i);
        auto time=int64_t(std::llround(plan.origin*player.rate))+i;
        player.run(data,right?2:1,n,plan,time,position,amount,bypass);
    }
}
void delayTest(int rate,bool gang,int block) {
    ba::Player p;
    p.prepare(rate,gang);
    int delay=int(std::round(rate*(gang?.160:.025)));
    check(p.latency==delay,"latency");
    ba::Plan plan;
    plan.origin=-2;plan.span=1;
    plan.phase={-.01f,true,.9f};
    plan.moves[0]={0,.01f};plan.count=1;
    Samples x(delay*3+137),y(x.size());
    for(int i=0;i<int(x.size());++i) {
        x[i]=float(i%723-255)*.003f;
        y[i]=float(i%253-148)*.01f;
    }
    for(int pass=0;pass<(gang?3:2);++pass) {
        auto a=x,b=y;
        p.reset();
        render(p,plan,a,block,pass==0?0.f:1.f,pass==1,pass!=2,&b);
        for(int i=0;i<int(x.size());++i) {
            check(a[i]==(i<delay?0:x[i-delay]),"bypass/zero/no position L");
            check(b[i]==(i<delay?0:y[i-delay]),"bypass/zero/no position R");
        }
    }
}
void phaseTest(int rate,int block) {
    ba::Player p;
    p.prepare(rate,false);
    ba::Plan plan;
    int n=rate/8;
    for(float at:{-.020f,.020f,0.f}) {
        p.reset();
        plan.phase={at,true,1};
        Samples x(n),y(n);
        x[n/2]=.6f;y[n/2+7]=-.5f;
        render(p,plan,x,block,1,false,false,&y);
        int expected=n/2+p.latency-int(std::round(at*rate));
        check(std::abs(x[expected]+.6f)<.001f && std::abs(y[expected+7]-.5f)<.001f,
              "signed delay/polarity/stereo");
    }
    p.reset();
    plan.phase={float(33.375/rate),false,.8f};
    Samples x(n);
    double w=tau*3800/rate;
    for(int i=0;i<n;++i) x[i]=float(.7*std::sin(w*i));
    render(p,plan,x,block);
    for(int i=p.latency;i<n;++i)
        check(std::abs(x[i]-.7*std::sin(w*(i-p.latency+33.375)))<.001,"fractional tap");

    // A polarity switch should crossfade continuously on a sustained input.
    p.reset();
    plan.phase={0,false,1};
    Samples dc(n,.5f);
    render(p,plan,dc,block);
    plan.phase.invert=true;
    dc.assign(n,.5f);
    render(p,plan,dc,block);
    check(dc.front()==.5f && dc.back()==-.5f,"phase enable transition");
    for(int i=1;i<n;++i) check(std::abs(dc[i]-dc[i-1])<.004,"phase switch discontinuity");
    dc.assign(n,.5f);
    render(p,plan,dc,block,0);
    check(dc.front()==-.5f && dc.back()==.5f,"phase disable transition");
}
void gangTest(int rate,int block) {
    ba::Player p;
    p.prepare(rate,true);
    std::vector<ba::Cue> cues={{.25f,.06f,1},{.69f,-.04f,1},{1.12f,.02f,1}};
    Samples x(rate*2);
    int length=rate/14;
    for(auto c:cues) {
        int start=int(std::round((c.time+c.advance)*rate));
        for(int i=0;i<length;++i) x[start+i]=float(.7*std::cos(tau*277*i/rate));
    }
    auto plan=ba::buildPlan(cues,x.data(),int(x.size()),rate,7.5);
    check(plan.valid() && plan.matched==3 && plan.origin==7.5,"cue plan");
    for(int i=1;i<plan.count;++i)
        check(plan.moves[i].at>plan.moves[i-1].at,"nonmonotonic plan");
    for(float amount:{1.f,.5f,0.f}) {
        p.reset();
        auto y=x;
        render(p,plan,y,block,amount);
        Samples expected(x.size());
        for(auto c:cues) {
            int start=int(std::round((c.time+c.advance)*rate));
            int to=start+p.latency-int(std::round(rate*c.advance*amount));
            std::copy_n(x.data()+start,length,expected.data()+to);
        }
        // Bit equality throughout each tone tests timing and pitch retention.
        check(y==expected,"Gang timing, amount and pitch");
    }
}
void publicationTest() {
    ba::Plans plans;
    ba::Plan p;
    p.phase={.005f,true,.8f};
    plans.publish(p);
    auto* held=plans.take();
    check(held!=nullptr,"plan acquisition");
    for(int i=0;i<100;++i) {
        p.phase.advance=.0001f*i;
        plans.publish(p);
        check(held->phase.advance==.005f,"active plan overwritten");
    }
    plans.release();
    check(plans.saved().phase.advance==p.phase.advance,"save latest plan");
}
void benchmark(bool gang,int voices,int channels,bool rotate=false) {
    constexpr int rate=48000,block=128;
    ba::Plan plan;
    plan.span=1;
    plan.phase={float(-107.28/rate),true,1};
    if(rotate)plan.phase.poleHz=215;
    for(int i=0;i<7;++i) plan.moves[plan.count++]={.12f*i,(i%2?.024f:-.015f)};
    std::vector<ba::Player> players(voices);
    for(auto& p:players) p.prepare(rate,gang);
    Samples data(voices*channels*rate);
    for(int i=0;i<int(data.size());++i) data[i]=float(i%199-90)*.005f;
    auto before=std::clock();
    for(int i=0;i<rate;i+=block) {
        for(int v=0;v<voices;++v) {
            float* start=data.data()+v*channels*rate;
            float* ptr[2]={start+i,channels==2?start+i+rate:nullptr};
            players[v].run(ptr,channels,block,plan,i,true,1);
        }
    }
    double seconds=double(std::clock()-before)/CLOCKS_PER_SEC;
    double energy=0;
    for(float v:data) energy+=double(v)*v;
    check(energy>0 && std::isfinite(energy),"benchmark output");
    std::printf("%s %d x %s 1 s audio, 48 kHz, 128 frames: %.3f ms CPU, %.3f%% of one core\n",
        gang?"Gang":rotate?"Phase + rotation":"Phase",voices,channels==1?"mono":"stereo",seconds*1000,seconds*100);
}
}
int main() {
    for(int rate:{44100,48000,88200,96000,176400,192000}) {
        for(int block:{16,127,512,1024}) {
            delayTest(rate,false,block);
            delayTest(rate,true,block);
            phaseTest(rate,block);
            gangTest(rate,block);
        }
    }
    phaseTest(48000,1);
    gangTest(48000,1);
    publicationTest();
    for(bool gang:{false,true}) {
        benchmark(gang,1,2);
        benchmark(gang,24,1);
    }
    benchmark(false,1,2,true);
    benchmark(false,24,1,true);
    std::puts("Playback checks passed.");
}
