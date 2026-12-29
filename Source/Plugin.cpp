#include <juce_audio_processors/juce_audio_processors.h>
#include "Clip.h"
#include <cstring>

using namespace juce;
using State = AudioProcessorValueTreeState;

static State::ParameterLayout parameters() {
    State::ParameterLayout l;
    auto decibels = [&](const char* id,const char* name,float minimum,float maximum) {
        l.add(std::make_unique<AudioParameterFloat>(ParameterID{id,1},name,
            NormalisableRange<float>(minimum,maximum,.01f),0.f,
            AudioParameterFloatAttributes().withLabel("dB")
            .withStringFromValueFunction([](float v,int){return String(v,2);})
            .withValueFromStringFunction([](const String& v){return v.getFloatValue();})));
    };
    decibels("threshold","Threshold",-48,0);
    l.add(std::make_unique<AudioParameterBool>(ParameterID{"soft",1},"Soft",false));
    decibels("output","Output",-18,18);
    return l;
}

// A frame holds 5 ms of peaks. Keep the history available when the editor
// opens. The audio thread never waits for a reader, even on an offline bounce.
struct History {
    static constexpr unsigned size = 1000, ring = 2048;
    using Word = std::uint64_t;
    static_assert(sizeof(ba::Peaks)==sizeof(Word) && std::atomic<Word>::is_always_lock_free);
    std::atomic<Word> records[ring]{};
    std::atomic<unsigned> end{0}, generation{0};
    unsigned seq = 0;
    int sampleRate = 48000, pending = 0;
    ba::Peaks maxima;
    void reset(double sr) {
        sampleRate = std::max(200,int(std::round(sr)));
        pending = 0; maxima = {};
        for (auto& a:records) a.store(0,std::memory_order_relaxed);
        seq = 0; end.store(0);
        generation.fetch_add(1);
    }
    void push(ba::Peaks sample) {
        maxima.input = std::max(maxima.input,sample.input);
        maxima.output = std::max(maxima.output,sample.output);
        pending += 200;
        if (pending >= sampleRate) {
            Word v;
            std::memcpy(&v,&maxima,sizeof(v));
            records[seq%ring].store(v,std::memory_order_relaxed);
            end.store(++seq,std::memory_order_release);
            pending -= sampleRate; maxima = {};
        }
    }
    ba::Peaks get(unsigned position) const {
        auto word = records[position%ring].load(std::memory_order_relaxed);
        ba::Peaks result;
        std::memcpy(&result,&word,sizeof(result));
        return result;
    }
};

struct Processor final : AudioProcessor {
    State state{*this,nullptr,"BAClip",parameters()};
    std::atomic<float>* t = state.getRawParameterValue("threshold");
    std::atomic<float>* s = state.getRawParameterValue("soft");
    std::atomic<float>* g = state.getRawParameterValue("output");
    ba::Clip engine;
    History history;
    Processor() : AudioProcessor(BusesProperties().withInput("Input",AudioChannelSet::stereo(),true)
                                                 .withOutput("Output",AudioChannelSet::stereo(),true)) {
        setLatencySamples(ba::latency);
    }
    bool isBusesLayoutSupported(const BusesLayout& l) const override {
        auto a = l.getMainInputChannelSet();
        return a == l.getMainOutputChannelSet() && (a == AudioChannelSet::mono() || a == AudioChannelSet::stereo());
    }
    void prepareToPlay(double rate,int) override {
        engine.prepare(rate);
        history.reset(rate);
        setLatencySamples(ba::latency);
    }
    void reset() override { engine.reset(); history.reset(getSampleRate()); }
    void releaseResources() override {}
    const String getName() const override { return "BA Clip"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 2.*ba::latency/44100.; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const String getProgramName(int) override { return "Default"; }
    void changeProgramName(int,const String&) override {}
    void getStateInformation(MemoryBlock& b) override {
        copyXmlToBinary(*state.copyState().createXml(),b);
    }
    void setStateInformation(const void* data,int n) override {
        if (auto xml=getXmlFromBinary(data,n); xml && xml->hasTagName("BAClip"))
            state.replaceState(ValueTree::fromXml(*xml));
    }
    void processBlock(AudioBuffer<float>& b,MidiBuffer&) override { render(b,false); }
    void processBlockBypassed(AudioBuffer<float>& b,MidiBuffer&) override { render(b,true); }
    void render(AudioBuffer<float>& b,bool bypass) {
        ScopedNoDenormals guard;
        auto count = b.getNumChannels();
        if (count < 1 || count > 2) return;
        ba::Controls p{t->load(),s->load(),g->load()};
        engine.run<true>(b.getArrayOfWritePointers(),count,b.getNumSamples(),p,bypass,
                         [this](ba::Peaks peaks) { history.push(peaks); });
    }
    bool hasEditor() const override {return true;}
    AudioProcessorEditor* createEditor() override;
};
#include "Panel.h"
AudioProcessorEditor* Processor::createEditor() { return new Panel(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() {return new Processor;}
