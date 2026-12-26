#include "../Source/Plugin.cpp"
#include <iostream>
using namespace juce;
struct Running : AudioPlayHead {
    Optional<PositionInfo> getPosition() const override {
        PositionInfo info;
        info.setIsPlaying(true);
        return info;
    }
};
int main() {
    Running play;
    ScopedJuceInitialiser_GUI gui;
    auto a = std::make_unique<Processor>();
    a->prepareToPlay(48000, 128);
    a->setCurrentProgram(3);
    AudioBuffer<float> b(2, 128);
    MidiBuffer m;
    int index = 0;
    auto block = [&] {
        for (int i = 0; i < 128; i++, index++)
            for (int c = 0; c < 2; c++)
                b.setSample(c, i, .2f * std::sin(.130899694 * index) * (c ? -1 : 1));
        a->processBlock(b, m);
    };
    for (int j = 0; j < 400; j++)
        block();
    MemoryBlock state;
    a->getStateInformation(state);
    // Optional release comparison. The same harness also runs on the 0.1.0 sources.
    if (!File::getCurrentWorkingDirectory().getChildFile("VocalDensity.state")
             .replaceWithData(state.getData(), state.getSize()))
        return 7;
    float g = a->tape.learned.load();
    a = std::make_unique<Processor>();
    a->prepareToPlay(48000, 128);
    a->setStateInformation(state.getData(), int(state.getSize()));
    block();
    if (!g || std::abs(g - a->tape.learned.load()) > .00001 || std::abs(a->values[0]->load() - 54) > .001)
        return 1;
    auto panel = std::unique_ptr<Panel>(static_cast<Panel *>(a->createEditor()));
    for (int j = 0; j < 40; j++)
        block();
    panel->timerCallback();
    if (panel->meter <= 0 || panel->bins[1][256] < .001f)
        return 2;
    auto image = panel->createComponentSnapshot(panel->getLocalBounds());
    {
        File f = File::getCurrentWorkingDirectory().getChildFile("BA-Tape.png");
        FileOutputStream stream(f);
        stream.setPosition(0);
        stream.truncate();
        PNGImageFormat().writeImageToStream(image, stream);
    }
    panel.reset();
    a->reset();
    b.clear();
    b.setSample(0, 0, 3);
    a->processBlockBypassed(b, m);
    if (b.getSample(0, ba::latency) != 3)
        return 3;
    a->reset();
    index = 0;
    block();
    AudioBuffer<float> realtime(b);
    a->setNonRealtime(true);
    a->reset();
    index = 0;
    block();
    for (int i = 0; i < 128; i++)
        if (b.getSample(0, i) != realtime.getSample(0, i))
            return 4;
    a->tape.request.store(0);
    for (int i = 0; i < 400; i++) {
        b.clear();
        a->processBlock(b, m);
    }
    if (a->tape.learned.load() != 0)
        return 5;
    for (int i = 0; i < 400; i++)
        block();
    if (a->tape.learned.load() == 0)
        return 6;
    std::cout << "factor,editors,instances,channels,percent_one_core\n";
    for (int q = 0; q < 4; q++)
        for (int count : {1, 10, 24, 40})
            for (int open : {0, 1}) {
                std::vector<std::unique_ptr<Processor>> processors;
                std::vector<std::unique_ptr<Panel>> editors;
                int channels = count == 1 ? 2 : 1;
                b.setSize(channels, 128);
                for (int j = 0; j < count; j++) {
                    auto &proc = processors.emplace_back(std::make_unique<Processor>());
                    proc->setPlayConfigDetails(channels, channels, 48000, 128);
                    proc->setPlayHead(&play);
                    proc->prepareToPlay(48000, 128);
                    proc->setCurrentProgram(3);
                    proc->state.getParameter("quality")->setValueNotifyingHost(q / 3.f);
                    // Start with fixed unity calibration, as in an already learned session.
                    proc->tape.request.store(1.f);
                    if (open)
                        editors.emplace_back(static_cast<Panel *>(proc->createEditor()));
                }
                AudioBuffer<float> src(channels, 128);
                for (int c = 0; c < channels; c++)
                    for (int j = 0; j < 128; j++)
                        src.setSample(c, j, .2f * std::sin(.14726216 * j));
                Graphics graphics(image);
                for (auto &e : editors)
                    e->paintEntireComponent(graphics, false);
                auto start = Time::getMillisecondCounterHiRes();
                for (int j = 0; j < 375; j++) {
                    for (auto &proc : processors) {
                        for (int c = 0; c < channels; c++)
                            b.copyFrom(c, 0, src, c, 0, 128);
                        proc->processBlock(b, m);
                    }
                    if (j * 20 / 375 != (j + 1) * 20 / 375)
                        for (auto &e : editors) {
                            e->timerCallback();
                            Graphics::ScopedSaveState clip(graphics);
                            graphics.reduceClipRegion(0, 50, 1100, 300);
                            e->paintEntireComponent(graphics, false);
                        }
                }
                std::cout << (1 << q) << "," << open * count << "," << count << "," << channels << ","
                          << (Time::getMillisecondCounterHiRes() - start) * .1 << std::endl;
            }
}
