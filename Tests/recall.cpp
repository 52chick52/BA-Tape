#include "../Source/Plugin.cpp"
#include <iostream>
using namespace juce;
struct Play : AudioPlayHead {
    bool running;
    Optional<PositionInfo> getPosition() const override {
        PositionInfo x;
        x.setIsPlaying(running);
        return x;
    }
};
void check(bool x, int n) {
    if (!x) {
        std::cerr << "FAIL line " << n << "\n";
        std::exit(1);
    }
}
#define VERIFY(x) check((x), __LINE__)
int main() {
    ScopedJuceInitialiser_GUI gui;
    MidiBuffer m;
    Play head;
    head.running = true;
    for (int i = 0; i < 16; ++i) {
        auto p = std::make_unique<Processor>();
        p->prepareToPlay(48000, 128);
        VERIFY(p->getNumPrograms() == 16 && p->getLatencySamples() == 40);
        p->setCurrentProgram(i);
        VERIFY(p->getCurrentProgram() == i && p->getProgramName(i) == patches[i].name);
        int expect[] = {patches[i].drive, patches[i].mode, patches[i].mix, 0, 1, patches[i].q};
        for (int j = 0; j < 6; ++j)
            VERIFY(std::abs(p->values[j]->load() - expect[j]) < .001);
        AudioBuffer<float> audio(2, 128);
        for (int b = 0; b < 400; ++b) {
            for (int c = 0; c < 2; ++c)
                for (int k = 0; k < 128; ++k)
                    audio.setSample(c, k, (c ? .05f : .96f) * std::sin(.1256637f * (b * 128 + k)));
            p->processBlock(audio, m);
            for (int c = 0; c < 2; ++c)
                for (int k = 0; k < 128; ++k)
                    VERIFY(std::isfinite(audio.getSample(c, k)));
        }
        VERIFY(p->tape.learned.load() > .2 && p->tape.learned.load() < .3);
        VERIFY(!p->viewing && p->fifo.getNumReady() == 0);
        MemoryBlock state;
        p->getStateInformation(state);
        auto r = std::make_unique<Processor>();
        r->setStateInformation(state.getData(), state.getSize());
        r->prepareToPlay(48000, 128);
        VERIFY(r->getCurrentProgram() == i);
        for (int j = 0; j < 6; ++j)
            VERIFY(std::abs(r->values[j]->load() - expect[j]) < .001);
        audio.clear();
        r->processBlock(audio, m);
        VERIFY(std::abs(p->tape.learned.load() - r->tape.learned.load()) < .0001);
        p->reset();
        r->reset();
        r->setNonRealtime(true);
        for (int b = 0; b < 40; ++b) {
            for (int c = 0; c < 2; ++c)
                for (int k = 0; k < 128; ++k)
                    audio.setSample(c, k, (c ? .05f : .96f) * std::sin(.1256637f * (b * 128 + k)));
            AudioBuffer<float> bounced(audio);
            p->processBlock(audio, m);
            r->processBlock(bounced, m);
            for (int c = 0; c < 2; ++c)
                for (int k = 0; k < 128; ++k)
                    VERIFY(std::abs(audio.getSample(c, k) - bounced.getSample(c, k)) < .0001);
        }
    }
    std::cout << "All 15 factory presets plus Default passed parameter, state, calibration, finite "
                 "output and 5120-frame offline comparison\n";
    for (int s : {44100, 48000, 88200, 96000, 176400, 192000})
        for (int chans : {1, 2})
            for (int q = 0; q < 4; ++q) {
                Processor p;
                p.setPlayConfigDetails(chans, chans, s, 64);
                p.state.getParameter("quality")->setValueNotifyingHost(q / 3.f);
                p.prepareToPlay(s, 64);
                auto source = [](int k, int c) {
                    return k < 0 ? 0.f : 6.3f * std::sin(float(k * .621 - c));
                };
                int pos = 0;
                for (int n : {1, 9, 16, 32, 64, 127, 1000, 8192}) {
                    AudioBuffer<float> b(chans, n);
                    for (int c = 0; c < chans; c++)
                        for (int i = 0; i < n; i++)
                            b.setSample(c, i, source(pos + i, c));
                    p.processBlock(b, m);
                    for (int c = 0; c < chans; c++)
                        for (int i = 0; i < n; i++)
                            VERIFY(b.getSample(c, i) == source(pos + i - 40, c));
                    pos += n;
                }
            }
    std::cout << "Processor exact 40-sample compensated Drive-zero null: 48 rate/layout/quality "
                 "combinations, blocks 1 to 8192, hot +/-6.3 input\n";
    Processor p;
    p.setPlayHead(&head);
    p.prepareToPlay(48000, 128);
    p.setCurrentProgram(3);
    auto panel = std::unique_ptr<Panel>(static_cast<Panel *>(p.createEditor()));
    AudioBuffer<float> b(2, 128);
    auto run = [&] {
        for (int i = 0; i < 40; i++) {
            for (int k = 0; k < 128; k++)
                for (int c = 0; c < 2; c++)
                    b.setSample(c, k, std::sin(.14726216f * k) * .2f);
            p.processBlock(b, m);
        }
        panel->timerCallback();
    };
    run();
    VERIFY(p.playing && panel->angle > 0 && panel->meter > 0);
    float angle = panel->angle;
    head.running = false;
    run();
    VERIFY(!p.playing && panel->angle == angle);
    for (auto id : {"drive", "mix"}) {
        p.state.getParameter(id)->setValueNotifyingHost(0);
        run();
        VERIFY(!panel->show && panel->meter == 0);
        for (auto v : panel->bins[1])
            VERIFY(v == 0);
        p.state.getParameter(id)->setValueNotifyingHost(1);
        run();
        VERIFY(panel->show && panel->meter > 0);
    }
    for (int size : {825, 1760}) {
        panel->setSize(size, size * 560 / 1100);
        auto graphic = panel->createComponentSnapshot(panel->getLocalBounds());
        VERIFY(graphic.getWidth() == size);
        FileOutputStream out(
            File::getCurrentWorkingDirectory().getChildFile("Size" + String(size) + ".png"));
        out.setPosition(0);
        out.truncate();
        PNGImageFormat().writeImageToStream(graphic, out);
    }
    panel.reset();
    VERIFY(!p.viewing);
    std::cout << "Meter, FFT suppression, playhead motion, resizes and editor close passed\n";
}
