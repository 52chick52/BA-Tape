#include "../Source/Plugin.cpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
using namespace juce;
namespace {
void check(bool passed, const char *message) {
    if (!passed) {
        std::fprintf(stderr, "Display check failed at %s\n", message);
        std::exit(1);
    }
}
void set(Processor &p, const char *id, float value) {
    auto *v = p.state.getParameter(id);
    v->setValueNotifyingHost(v->convertTo0to1(value));
}
void snapshot(Panel &panel, const char *name) {
    auto image = panel.createComponentSnapshot(panel.getLocalBounds());
    auto f = File::getCurrentWorkingDirectory().getChildFile(name);
    FileOutputStream stream(f);
    stream.setPosition(0);
    stream.truncate();
    check(PNGImageFormat().writeImageToStream(image, stream), "save screenshot");
}
float findThird(const ba::Peaks &peaks) {
    for (int i = 0; i < peaks.count; ++i) {
        auto &peak = peaks.items[i];
        check(peak.harmonic > 1, "no false fundamental");
        if (peak.harmonic == 3) {
            check(std::abs(peak.hz - 3000) < 2.f, "H3 position");
            return peak.db;
        }
    }
    return -120.f;
}
} // namespace
int main(int argc, char **argv) {
    ScopedJuceInitialiser_GUI gui;
    if (argc > 1) {
        MemoryBlock state;
        check(File::getCurrentWorkingDirectory().getChildFile(argv[1]).loadFileAsData(state), "read 0.1.1 state");
        auto restored = std::make_unique<Processor>();
        restored->setStateInformation(state.getData(), int(state.getSize()));
        restored->prepareToPlay(48000, 128);
        AudioBuffer<float> silence(2, 128);
        silence.clear();
        MidiBuffer m;
        restored->processBlock(silence, m);
        check(restored->getCurrentProgram() == 3 && std::abs(restored->values[0]->load() - 54.f) < .001f &&
              std::abs(restored->values[2]->load() - 76.f) < .001f && restored->tape.learned.load() > 0.f, "old session recall");
        std::puts("Restored 0.1.1 Vocal Density parameters and learned calibration.");
    }
    auto proc = std::make_unique<Processor>();
    auto &p = *proc;
    p.prepareToPlay(48000, 128);
    std::unique_ptr<Panel> panel(static_cast<Panel *>(p.createEditor()));
    auto toggle = [&] {
        panel->testTone.setToggleState(!panel->testTone.getToggleState(), dontSendNotification);
        panel->testTone.onClick();
    };
    toggle();
    check(!p.tape.learned.load() && panel->peaks.count == 0, "silent preview at zero");
    for (int hz : {44100, 48000, 88200, 96000, 176400, 192000}) {
        p.prepareToPlay(hz, 128);
        set(p, "mode", 0);
        set(p, "mix", 100);
        float previous = -120;
        for (float d : {10.f, 30.f, 60.f, 100.f}) {
            set(p, "drive", d);
            panel->timerCallback();
            check(std::abs(panel->peaks.fundamental - 1000) < 2.f, "input frequency");
            float db = findThird(panel->peaks);
            check(db > previous, "rising third harmonic");
            previous = db;
            std::printf("%d Hz sample rate, Drive %.0f, H3 %.2f dBFS, %d visible peaks\n", hz, d, db, panel->peaks.count);
        }
        if (hz == 48000)
            snapshot(*panel, "Tone.png");
        set(p, "mix", 50);
        panel->timerCallback();
        check(std::abs(findThird(panel->peaks) - previous + 6.0206f) < .1f, "half Mix");
        set(p, "mix", 0);
        panel->timerCallback();
        check(panel->peaks.count == 0 && panel->meter == 0, "dry clears peaks");
        set(p, "mix", 100);
        set(p, "mode", 1);
        panel->timerCallback();
        check(findThird(panel->peaks) < previous - 6 && findThird(panel->peaks) > -95, "Master headroom");
    }
    check(!p.tape.learned.load(), "test tone cannot calibrate real tape");
    p.prepareToPlay(48000, 128);
    auto other = std::make_unique<Processor>();
    other->prepareToPlay(48000, 128);
    p.setCurrentProgram(3);
    other->setCurrentProgram(3);
    AudioBuffer<float> a(2, 128), b(2, 128);
    MidiBuffer midi;
    for (int step = 0; step < 650; ++step) {
        if (step == 96 || step == 220 || step == 442)
            toggle();
        for (int j = 0; j < 128; ++j) {
            const double phase = 6.283185307179586 * (step * 128 + j) / 48000;
            for (int ch = 0; ch < 2; ++ch) {
                float x = float(.13 * std::sin(phase * (480 + ch * 20)) + .15 * std::sin(phase * 831));
                a.setSample(ch, j, x);
                b.setSample(ch, j, x);
            }
        }
        p.processBlock(a, midi);
        other->processBlock(b, midi);
        if (step % 19 == 0)
            panel->timerCallback();
        for (int ch = 0; ch < 2; ++ch)
            check(!std::memcmp(a.getReadPointer(ch), b.getReadPointer(ch), 128 * sizeof(float)), "test tone leaked to audio");
        check(p.tape.learned.load() == other->tape.learned.load(), "live trim changed");
    }
    check(!panel->testTone.getToggleState() && panel->peaks.count > 0 && panel->peaks.fundamental == 0,
          "two-note input must show unnumbered real residual peaks");
    for (int i = 0; i < panel->peaks.count; ++i)
        check(panel->peaks.items[i].harmonic == 0, "false harmonic number on mixed input");
    snapshot(*panel, "TwoTone.png");
    std::puts("Passed: display-only test, live two-tone peaks, exact output and calibration across toggles.");
}
