#include <juce_audio_processors/juce_audio_processors.h>
#include "Session.h"

namespace ba {
using namespace juce;

struct Processor final : AudioProcessor, private Timer {
    SharedResourcePointer<Hub> hub;
    Ptr node=hub->attach();
    Player engine;
    int notified=0;
    Processor():AudioProcessor(BusesProperties().withInput("Input",AudioChannelSet::stereo(),true)
                                                 .withOutput("Output",AudioChannelSet::stereo(),true)) {
        setLatencySamples(delay(gang,44100));
        startTimer(400);
    }
    ~Processor() override {stopTimer();node->active=false;}
    void timerCallback() override {
        int rev=node->revision.load();
        if(rev!=notified){
            notified=rev;
            updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
        }
    }
    bool isBusesLayoutSupported(const BusesLayout& l) const override {
        auto a=l.getMainInputChannelSet();
        return a==l.getMainOutputChannelSet() && (a==AudioChannelSet::mono()||a==AudioChannelSet::stereo());
    }
    void prepareToPlay(double rate,int) override {
        engine.prepare(rate,gang);
        setLatencySamples(engine.latency);
    }
    void reset() override {engine.reset();}
    void releaseResources() override {}
    const String getName() const override {return ba::name;}
    bool acceptsMidi() const override {return false;}
    bool producesMidi() const override {return false;}
    double getTailLengthSeconds() const override {return gang?.305:.047;}
    int getNumPrograms() override {return 1;}
    int getCurrentProgram() override {return 0;}
    void setCurrentProgram(int) override {}
    const String getProgramName(int) override {return "Default";}
    void changeProgramName(int,const String&) override {}
    bool hasEditor() const override {return true;}
    AudioProcessorEditor* createEditor() override;
    void updateTrackProperties(const TrackProperties& props) override {
        std::lock_guard<std::mutex> lock(node->state);
        node->label=props.name.value_or(String()).substring(0,64);
    }

    // Recall only the correction map. No PCM or other tracks' data are saved.
    static constexpr int stateID=gang?0x474e4701:0x50485301;
    static constexpr int bodyID=0x42445901;
    static constexpr int bodyBytes=20+12*Phase::points;
    void getStateInformation(MemoryBlock& bytes) override {
        std::lock_guard<std::mutex> lock(node->state);
        auto p=node->plans.saved();
        MemoryOutputStream s(bytes,false);
        s.writeInt(stateID);s.writeInt(node->group);s.writeBool(node->guide);
        s.writeBool(node->enabled);s.writeInt(node->strength);
        s.writeDouble(p.origin);s.writeDouble(p.span);
        s.writeFloat(p.phase.advance);s.writeBool(p.phase.invert);s.writeFloat(p.phase.confidence);
        s.writeInt(p.matched);s.writeFloat(p.average);s.writeInt(p.count);
        for(int i=0;i<p.count;i++) {s.writeFloat(p.moves[i].at);s.writeFloat(p.moves[i].advance);}
        if(!gang && p.phase.bodyHz>0) {
            s.writeInt(bodyID);s.writeFloat(p.phase.bodyHz);s.writeFloat(p.phase.poleHz);
            s.writeFloat(p.phase.before);s.writeFloat(p.phase.after);
            for(auto x:p.phase.plot) {s.writeFloat(x.solo);s.writeFloat(x.original);s.writeFloat(x.aligned);}
        }
    }
    void setStateInformation(const void* bytes,int length) override {
        if(!bytes||length<51)return;
        MemoryInputStream s(bytes,size_t(length),false);
        if(s.readInt()!=stateID)return;
        int group=s.readInt();
        bool guide=s.readBool(),on=s.readBool();
        int amount=s.readInt();
        Plan p;
        p.origin=s.readDouble();p.span=s.readDouble();
        p.phase.advance=s.readFloat();p.phase.invert=s.readBool();p.phase.confidence=s.readFloat();
        p.matched=s.readInt();p.average=s.readFloat();p.count=s.readInt();
        if(group<0||group>3||amount<0||amount>100||p.count<0||p.count>maxMoves
           ||p.matched<0||p.matched>maxMoves
           ||!(std::abs(p.origin)<1.e9 && p.span>=0 && p.span<=duration(gang)+.001
                && std::abs(p.phase.advance)<=.02001 && p.phase.confidence>=0 && p.phase.confidence<=1
                && p.average>=0 && p.average<.141)
           ||(gang?p.phase.confidence!=0:p.count!=0))return;
        bool extended=!gang && s.getNumBytesRemaining()==bodyBytes;
        if(!extended && s.getNumBytesRemaining()!=8*p.count)return;
        if(extended) {
            if(s.readInt()!=bodyID)return;
            auto& q=p.phase;
            q.bodyHz=s.readFloat();q.poleHz=s.readFloat();q.before=s.readFloat();q.after=s.readFloat();
            if(!(q.confidence>0 && q.bodyHz>=70 && q.bodyHz<=400 &&
                 (q.poleHz==0 || (q.poleHz>=55 && q.poleHz<=650)) &&
                 std::abs(q.before)<=1 && std::abs(q.after)<=1))return;
            for(auto& pt:q.plot) {
                pt={s.readFloat(),s.readFloat(),s.readFloat()};
                if(!(pt.solo>=0 && pt.solo<=1.001 && std::abs(pt.original)<=1.001 && std::abs(pt.aligned)<=1.001))return;
            }
        }
        for(int i=0;i<p.count;++i) {
            auto& m=p.moves[i];m.at=s.readFloat();m.advance=s.readFloat();
            if(!(m.at>=0 && m.at<p.span && std::abs(m.advance)<=.14001 &&
                 (i==0 || m.at>p.moves[i-1].at))) return;
        }
        std::lock_guard<std::mutex> lock(node->state);
        node->enabled=on;node->group=group;node->guide=guide;node->strength=amount;
        if(!gang)p.phase.layers=p.matched;
        if(guide)p={};
        node->plans.publish(p);
        node->stage=p.valid()?matched:ready;
        ++node->revision;
    }
    void processBlock(AudioBuffer<float>& b,MidiBuffer&) override {render(b,false);}
    void processBlockBypassed(AudioBuffer<float>& b,MidiBuffer&) override {render(b,true);}
    void render(AudioBuffer<float>& b,bool bypass) {
        ScopedNoDenormals denormals;
        int64_t sample=0;
        bool valid=false,play=false;
        auto& cap=node->capture;
        if(gang||cap.gate.load()!=0) {
            if(auto* head=getPlayHead()) if(auto position=head->getPosition()) {
                if(auto t=position->getTimeInSamples()) {
                    sample=*t;valid=true;play=position->getIsPlaying();
                }
            }
        }
        if(cap.gate.load()==1 && !bypass)
            cap.write(b.getArrayOfReadPointers(),b.getNumChannels(),b.getNumSamples(),sample,engine.rate,valid,play);
        // Tracking the original audio while learning avoids double correction.
        float amount=(!node->guide && node->enabled && node->stage!=armed)
                    ?(gang?.01f*node->strength.load():1.f):0.f;
        static constexpr Plan dry{};
        auto p=node->plans.take();
        engine.run(b.getArrayOfWritePointers(),b.getNumChannels(),b.getNumSamples(),p?*p:dry,sample,valid,amount,bypass);
        node->plans.release();
    }
};
}
#include "Editor.h"
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){return new ba::Processor();}
