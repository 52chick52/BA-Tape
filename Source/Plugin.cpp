#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "Tape.h"
using namespace juce;
using State = AudioProcessorValueTreeState;
struct Patch {
    const char *name;
    int drive, mode, mix, q;
};
constexpr Patch patches[] = {{"Default", 0, 0, 100, 1},
                             {"Subtle Vocal Tape", 19, 0, 90, 1},
                             {"Vocal Warmth", 33, 0, 92, 1},
                             {"Vocal Density", 54, 0, 76, 1},
                             {"Bass Thickness", 43, 0, 95, 1},
                             {"Bass Saturation", 76, 0, 78, 2},
                             {"Snare Punch", 59, 0, 56, 1},
                             {"Drum Fatness", 52, 0, 83, 1},
                             {"Parallel Drum Tape", 92, 0, 32, 2},
                             {"Guitar Glue", 30, 0, 80, 1},
                             {"Backing Vocal Glue", 46, 0, 88, 1},
                             {"Drum Bus Tape", 84, 1, 90, 2},
                             {"Mix Bus Glue", 58, 1, 95, 2},
                             {"Mix Bus Warmth", 73, 1, 100, 2},
                             {"Mastering Polish", 43, 1, 100, 3},
                             {"Subtle Mastering", 28, 1, 90, 3}};
constexpr const char *ids[] = {"drive", "mode", "mix", "output", "auto", "quality"};
static State::ParameterLayout parameters() {
    State::ParameterLayout l;
    auto id = [](int i) { return ParameterID{ids[i], 1}; };
    auto range = [&](int i, String name, float lo, float hi, float value, String suffix) {
        l.add(std::make_unique<AudioParameterFloat>(id(i), name, NormalisableRange<float>(lo, hi, .01f),
                                                    value,
                                                    AudioParameterFloatAttributes().withLabel(suffix)));
    };
    range(0, "Drive", 0, 100, 0, "%");
    l.add(std::make_unique<AudioParameterChoice>(id(1), "Mode", StringArray{"Track", "Master"}, 0));
    range(2, "Mix", 0, 100, 100, "%");
    range(3, "Output", -18, 18, 0, "dB");
    l.add(std::make_unique<AudioParameterBool>(id(4), "Auto Gain", true));
    l.add(std::make_unique<AudioParameterChoice>(id(5), "Quality", StringArray{"1x", "2x", "4x", "8x"}, 1));
    return l;
}
struct Processor final : AudioProcessor {
    State state{*this, nullptr, "BATape", parameters()};
    std::atomic<float> *values[6];
    ba::Tape tape;
    std::atomic<bool> viewing{false}, playing{false};
    std::atomic<int> program{0};
    std::atomic<float> rate{48000};
    AbstractFifo fifo{32768};
    std::vector<ba::Frame> scope = std::vector<ba::Frame>(32768);
    Processor()
        : AudioProcessor(BusesProperties()
                             .withInput("Input", AudioChannelSet::stereo(), true)
                             .withOutput("Output", AudioChannelSet::stereo(), true)) {
        for (int i = 0; i < 6; i++)
            values[i] = state.getRawParameterValue(ids[i]);
        setLatencySamples(ba::latency);
    }
    bool isBusesLayoutSupported(const BusesLayout &l) const override {
        auto a = l.getMainInputChannelSet();
        return a == l.getMainOutputChannelSet() &&
               (a == AudioChannelSet::mono() || a == AudioChannelSet::stereo());
    }
    const String getName() const override { return "BA Tape II"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return .5; }
    void prepareToPlay(double sr, int) override {
        rate = float(sr);
        tape.prepare(sr);
        setLatencySamples(ba::latency);
    }
    void releaseResources() override {}
    void reset() override { tape.reset(); }
    int getNumPrograms() override { return int(std::size(patches)); }
    int getCurrentProgram() override { return program.load(); }
    const String getProgramName(int i) override {
        return isPositiveAndBelow(i, getNumPrograms()) ? patches[i].name : "";
    }
    void changeProgramName(int, const String &) override {}
    void setCurrentProgram(int i) override {
        if (!isPositiveAndBelow(i, getNumPrograms()))
            return;
        program = i;
        auto p = patches[i];
        int v[] = {p.drive, p.mode, p.mix, 0, 1, p.q};
        for (int j = 0; j < 6; j++) {
            auto *a = state.getParameter(ids[j]);
            a->setValueNotifyingHost(a->convertTo0to1(float(v[j])));
        }
    }
    void getStateInformation(MemoryBlock &b) override {
        auto tree = state.copyState();
        float pending = tape.request.load();
        tree.setProperty("calibration", pending >= 0 ? pending : tape.learned.load(), nullptr);
        tree.setProperty("patch", program.load(), nullptr);
        copyXmlToBinary(*tree.createXml(), b);
    }
    void setStateInformation(const void *b, int n) override {
        if (auto xml = getXmlFromBinary(b, n); xml && xml->hasTagName("BATape")) {
            auto tree = ValueTree::fromXml(*xml);
            float g = tree.getProperty("calibration", 0);
            tape.request = (g >= .063f && g < 16) ? g : 0;
            program = jlimit(0, getNumPrograms() - 1, int(tree.getProperty("patch", 0)));
            state.replaceState(tree);
        }
    }
    void render(AudioBuffer<float> &b, bool bypass) {
        ScopedNoDenormals guard;
        ba::Params p{values[0]->load() * .01f, values[1]->load(), values[2]->load() * .01f,
                     values[3]->load(),        values[4]->load(), int(values[5]->load())};
        if (bypass) {
            p.drive = p.output = 0;
            p.mix = 0;
        }
        auto data = b.getArrayOfWritePointers();
        int n = b.getNumSamples(), c = b.getNumChannels();
        if (!viewing.load()) {
            tape.run(data, c, n, p, [](ba::Frame) {});
            return;
        }
        bool moving = false;
        if (auto *head = getPlayHead())
            if (auto info = head->getPosition())
                moving = info->getIsPlaying();
        playing = moving;
        int a, na, z, nz, j = 0;
        fifo.prepareToWrite(n, a, na, z, nz);
        tape.run(data, c, n, p, [&](ba::Frame f) {
            if (j < na)
                scope[a + j] = f;
            else if (j < na + nz)
                scope[z + j - na] = f;
            ++j;
        });
        fifo.finishedWrite(na + nz);
    }
    void processBlock(AudioBuffer<float> &b, MidiBuffer &) override { render(b, false); }
    void processBlockBypassed(AudioBuffer<float> &b, MidiBuffer &) override { render(b, true); }
    bool hasEditor() const override { return true; }
    AudioProcessorEditor *createEditor() override;
};
#include "Panel.h"
AudioProcessorEditor *Processor::createEditor() { return new Panel(*this); }
AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new Processor; }
