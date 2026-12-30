#include "../Source/Plugin.cpp"
#include <cstdio>
#include <cstdlib>
#include <random>

namespace {
constexpr int sr=48000, block=128, frames=4*sr;
constexpr int64_t start=37*sr+sr/2;
constexpr int latency=ba::gang?7680:1200;
using Audio=std::vector<float>;
using Effect=ba::Processor;

void expect(bool ok,const char* label) {
    if (!ok) {std::fprintf(stderr,"%s failed - %s\n",ba::name,label);std::exit(1);}
}
struct Playhead final : juce::AudioPlayHead {
    int64_t sample=start;
    bool running=true;
    juce::Optional<PositionInfo> getPosition() const override {
        PositionInfo info;
        info.setTimeInSamples(sample);
        info.setTimeInSeconds(double(sample)/sr);
        info.setIsPlaying(running);
        return info;
    }
};
void prepare(Effect& p,Playhead& host) {
    p.setPlayHead(&host);
    p.setPlayConfigDetails(2,2,sr,block);
    p.prepareToPlay(sr,block);
    expect(p.getLatencySamples()==latency,"reported latency");
}

// Independent pitched attacks for the voices. The mic test uses an inverted
// delayed copy of each transient, as two mics on one drum would hear.
constexpr int times[]={250,660,1020,1510,1930,2440,2820,3210};
constexpr int lags[]={59,-46,86,18,-25,37,-78,36};
constexpr int micLag=147;
Audio probe(bool follower) {
    Audio a(frames);
    std::mt19937 random(ba::gang && follower?189:399);
    for(int w=0;w<8;++w) {
        int offset=times[w]*48+(follower?(ba::gang?lags[w]*48:micLag):0);
        for(int i=0;i<(ba::gang?7800:3000);++i) {
            double t=double(i)/sr;
            double noise=double(random())*(2./4294967296.)-1.;
            if(ba::gang) {
                auto phase=6.28318530718*((follower?211:137)+17*(w%3))*t;
                auto env=std::min(1.,t/.009)*std::min(1.,(7800-i)/1800.);
                double tone=.63*std::sin(phase)+.24*std::sin(2*phase+1.);
                a[offset+i]=float((follower?-.32:.52)*env*(tone+noise*std::exp(-t/.016)));
            } else {
                double hit=.65*noise*std::exp(-140*t)+.3*std::sin(989*t)*std::exp(-70*t);
                a[offset+i]=float((follower?-.5:1.)*hit);
            }
        }
    }
    return a;
}

void process(Effect& p,const Audio& src,int i,Audio* result=nullptr,bool bypass=false) {
    juce::AudioBuffer<float> buf(2,block);
    for(int ch=0;ch<2;++ch) buf.copyFrom(ch,0,src.data()+i,block);
    juce::MidiBuffer midi;
    if(bypass) p.processBlockBypassed(buf,midi);
    else p.processBlock(buf,midi);
    if(result) {
        auto l=buf.getReadPointer(0),r=buf.getReadPointer(1);
        expect(std::equal(l,l+block,r),"stereo timing");
        std::copy_n(l,block,result->data()+i);
    }
}
Audio render(Effect& p, Playhead& host,const Audio& src,bool bypass=false,int64_t origin=start) {
    p.reset();host.running=true;
    Audio y(frames);
    for(int i=0;i<frames;i+=block) {
        host.sample=origin+i;
        process(p,src,i,&y,bypass);
    }
    return y;
}
double offsetError(const Audio& signal) {
    double sum=0;
    for(int time:times) {
        int expected=latency+time*48;
        // Detect an attack after quiet. At the leading edge of the search
        // window the previous syllable can still be decaying.
        int i=expected-120*48, quiet=0;
        for(;i<expected+120*48;++i) {
            if(std::abs(signal[i])<.01f) ++quiet;
            else if(quiet>20*48) break;
            else quiet=0;
        }
        expect(i<expected+120*48,"missing syllable");
        sum+=std::abs(i-expected)/48.;
    }
    return sum/8;
}
void snapshot(Effect& p) {
    std::unique_ptr<juce::AudioProcessorEditor> ui(p.createEditor());
    expect(ui!=nullptr,"editor");
    auto image=ui->createComponentSnapshot(ui->getLocalBounds());
    auto file=juce::File::getCurrentWorkingDirectory().getChildFile(ba::gang?"Gang.png":"Phase.png");
    juce::FileOutputStream stream(file);
    stream.setPosition(0);stream.truncate();
    expect(juce::PNGImageFormat().writeImageToStream(image,stream),"editor image");
}

#if !BA_VOCAL
// No shared noise or transients. Test a live snare mic with a different,
// fixed sound triggered late, initially reversed upstream of BA Phase.
void layerCapture() {
    Playhead host;
    Effect top,dub;
    prepare(top,host);prepare(dub,host);
    top.node->label="Snare top";dub.node->label="Snare sample";
    auto& hub=*top.hub;
    Audio a(frames),b(frames),silent(frames);
    int j=0;
    for(auto when:times) {
        std::mt19937 live(192+j),sample(507);
        int lag=91+(j%3-1)*8;
        double old=0,prior=0;
        for(int k=0;k<sr/8;++k){
            double t=double(k)/sr;
            double s=sample()*(2./4294967296.)-1.,v=live()*(2./4294967296.)-1.;
            auto strike=[&](double hz,double rnd,double prev) {
                return float(.34*(std::sin(6.2831853*(hz*t+.05*(1.-std::exp(-185*t))))*std::exp(-42*t)
                        +.68*(rnd-prev)*std::exp(-39*t)+.53*rnd*std::exp(-705*t)));
            };
            a[when*48+k]=strike(181+j%3,v,old);
            b[when*48+k+lag]=-strike(191,s,prior);
            old=v;prior=s;
        }
        ++j;
    }
    auto learn=[&]{
        host.running=true;hub.learn(top.node);
        for(int i=0;i<frames;i+=block) {
            host.sample=start+i;
            process(top,a,i);process(dub,b,i);
        }
        host.running=false;
        process(top,silent,0);process(dub,silent,0);
        for(int i=0;i<1000 && hub.busy();++i)juce::Thread::sleep(10);
        expect(!hub.busy(),"snare learning finished on stop");
        return dub.node->plans.saved();
    };
    auto chosen=learn();
    std::printf("Snare top + separate sample, body matches %d, shift %.3f ms, flip %d\n",
                chosen.matched,chosen.phase.advance*1000,int(chosen.phase.invert));
    expect(chosen.matched>=5 && chosen.phase.invert && std::abs(chosen.phase.advance*sr-91)<36,"snare top and layer");
    auto normal=render(dub,host,b);
    snapshot(dub);
    hub.flip(dub.node);
    auto flipped=render(dub,host,b);
    for(int i=0;i<frames;++i)expect(flipped[i]==-normal[i],"manual flip preserves timing");
    juce::MemoryBlock bytes;dub.getStateInformation(bytes);
    expect(bytes.getSize()==51 || bytes.getSize()==51+Effect::bodyBytes,"state layout");
    dub.setStateInformation(bytes.getData(),51);
    expect(dub.node->plans.saved().phase.advance==chosen.phase.advance &&
           dub.node->plans.saved().phase.poleHz==0,"legacy 51-byte state accepted");
    hub.flip(dub.node);
    dub.setStateInformation(bytes.getData(),int(bytes.getSize()));
    expect(render(dub,host,b)==flipped && dub.node->plans.saved().matched==chosen.matched,"manual flip recall");
    for(auto& v:b)v=-v;
    auto opposite=learn();
    expect(!opposite.phase.invert && opposite.phase.advance==chosen.phase.advance &&
           render(dub,host,b)==normal,"upstream polarity reversal, invariant output");
    b=silent;
    auto dry=learn();
    expect(!dry.valid() && dry.phase.issue==ba::PhaseIssue::track,"input diagnostics");
    hub.flip(dub.node);
    auto trial=render(dub,host,a);
    for(int i=latency;i<frames;++i)expect(trial[i]==-a[i-latency],"manual polarity without match");
    std::puts("Upstream reversal, manual polarity, silent input and session compatibility passed");
    // Already aligned leading spikes with an opposed body. Verify AU session
    // round trip, display and output together with the new active filter.
    a=silent;b=silent;
    for(int when:times) {
        std::mt19937 attack(when);
        for(int k=0;k<sr/7;++k) {
            double t=double(k)/sr;
            double snap=.45*(attack()*(2./4294967296.)-1.)*std::exp(-500*t);
            double ring=.35*(1-std::exp(-220*t))*std::exp(-26*t);
            double angle=6.28318530718*201*t;
            a[when*48+k]=float(snap+ring*std::sin(angle));
            b[when*48+k]=float(snap+.83*ring*std::sin(angle+1.96));
        }
    }
    auto body=learn();
    expect(body.phase.poleHz>0 && std::abs(body.phase.bodyHz-201)<10 && !body.phase.invert,"body frequency and rotation");
    expect(body.phase.before<0 && body.phase.after>.7,"detected and corrected cancellation");
    auto rotated=render(dub,host,b);
    dub.getStateInformation(bytes);
    expect(bytes.getSize()==51+Effect::bodyBytes,"extended state size");
    hub.flip(dub.node);
    dub.setStateInformation(bytes.getData(),int(bytes.getSize()));
    expect(render(dub,host,b)==rotated && dub.node->plans.saved().phase.poleHz==body.phase.poleHz,"rotation recall");
    snapshot(dub);
    std::printf("Phase rotation saved and recalled, body %.1f Hz, shift %.3f ms, interaction %+.3f to %+.3f\n",
                body.phase.bodyHz,1000*body.phase.advance,body.phase.before,body.phase.after);
}
#endif
}

static void groupCapture() {
    Playhead host;
    Effect guide,dub,silent,other;
    for(auto* p:{&guide,&dub,&silent,&other})prepare(*p,host);
    auto& hub=*guide.hub;
    hub.join(other.node,1);
    auto group=hub.members(0);
    expect(group.size()==3 && hub.guides(group)==1 && guide.node->guide,"automatic guide");
    expect(hub.members(1).size()==1 && other.node->guide,"second group");
    hub.amount(dub.node,100);
    auto a=probe(false),b=probe(true);
    Audio silence(frames),dry(frames);
    std::copy_n(b.data(),frames-latency,dry.data()+latency);
    hub.learn(dub.node);
    expect(hub.busy() && hub.here(*silent.node) && !hub.here(*other.node),"capture routing");
    for(int i=0;i<frames;i+=block) {
        host.sample=start+i;
        // The host is free to render followers before the guide.
        process(dub,b,i);
        process(silent,silence,i);
        process(guide,a,i);
    }
    host.sample=start+frames;host.running=false;
    for(auto* p:{&dub,&silent,&guide})process(*p,silence,0);
    hub.current->finish=true;
    for(int i=0;i<1000 && hub.busy();++i)juce::Thread::sleep(10);
    expect(!hub.busy(),"analysis timed out");
    expect(guide.node->stage==ba::reference && !guide.node->plans.saved().valid(),"unmoved guide");
    expect(silent.node->stage==ba::missed && !silent.node->plans.saved().valid(),"silent rejection");
    expect(other.node->stage==ba::ready && other.node->strength==85,"isolated group");
    auto plan=dub.node->plans.saved();
    expect(dub.node->stage==ba::matched && plan.valid(),"capture and match");
    auto fixed=render(dub,host,b);
    if(ba::gang) {
        expect(plan.matched==8 && std::abs(plan.origin-37.5)<1.e-5,"mapped syllables and timeline");
        auto before=offsetError(dry),after=offsetError(fixed);
        // A 115 ms backwards step exceeds the 102 ms between input
        // syllables 6 and 7. A single jump can replay the previous vowel.
        for(int i=2620*48;i<2800*48;i++)
            expect(fixed[latency+i]==0,"replayed vowel in the pause");
        hub.amount(dub.node,50);
        auto half=offsetError(render(dub,host,b));
        std::printf("Eight synthetic syllables, mean onset error, dry %.2f ms, half %.2f ms, full %.2f ms\n",
                    before,half,after);
        expect(after<8 && half>after+10 && half<before-10,"timing improvement with strength");
        hub.amount(dub.node,100);
        expect(render(dub,host,b,false,start+10*sr)==dry,"no shift outside capture");
    } else {
        expect(plan.phase.invert && std::abs(plan.phase.advance*sr-micLag)<.1,"mic lag and polarity");
        double before=0,after=0;
        for(int i=latency;i<frames;++i) {
            double goal=a[i-latency]*.5;
            before+=std::pow(dry[i]-goal,2);
            after+=std::pow(fixed[i]-goal,2);
        }
        std::printf("Inverted transient test, measured %.3f samples, residual energy ratio %.8g\n",
                    plan.phase.advance*sr,after/before);
        expect(after<.001*before,"phase improvement");
    }
    expect(render(dub,host,b,true)==dry,"latency-preserving host bypass");
    hub.audition(guide.node,false);
    expect(render(dub,host,b)==dry && other.node->enabled,"audition original");
    hub.audition(dub.node,true);
    if(ba::gang) hub.amount(dub.node,81);
    auto live=render(dub,host,b);
    snapshot(dub);

    juce::MemoryBlock state;
    dub.getStateInformation(state);
    Effect recalled;
    recalled.setStateInformation(state.getData(),int(state.getSize()));
    prepare(recalled,host);
    auto saved=recalled.node->plans.saved();
    expect(saved.valid() && saved.count==plan.count && saved.origin==plan.origin,"recall plan");
    expect(!recalled.node->guide && recalled.node->strength==dub.node->strength.load(),"recall controls");
    recalled.setNonRealtime(true);
    expect(render(recalled,host,b)==live,"offline recall and timeline replay");
    hub.promote(dub.node);
    expect(dub.node->guide && !guide.node->guide && !recalled.node->plans.saved().valid(),
           "guide change clears old plan");
    std::puts("Group capture, guide, silent rejection, render, audition, bypass and recall passed");
}
int main() {
    juce::ScopedJuceInitialiser_GUI init;
    groupCapture();
   #if !BA_VOCAL
    layerCapture();
   #endif
    return 0;
}
