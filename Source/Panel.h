#pragma once
#include "Peaks.h"
namespace metal {
const Colour ink(0xff151212), gold(0xffffb442), cream(0xfff2d7b4), bronze(0xffad8969);
void label(Graphics &g, String s, float x, float y, float w, float size, Colour col = cream) {
    g.setColour(col);
    g.setFont(FontOptions(size, Font::bold).withKerningFactor(.07f));
    g.drawText(s, Rectangle<float>(x, y - 12, w, 24), Justification::centred);
}
void plate(Graphics &g, float x, float y, float w, float h, float r, Colour top, Colour bottom) {
    g.setGradientFill(ColourGradient(top, x, y, bottom, x, y + h, false));
    g.fillRoundedRectangle(x, y, w, h, r);
    g.setColour(Colours::black.withAlpha(.85f));
    g.drawRoundedRectangle(x, y, w, h, r, 2);
    g.setColour(cream.withAlpha(.26f));
    g.drawRoundedRectangle(x + 2, y + 2, w - 4, h - 4, r, 1);
}
void disc(Graphics &g, float x, float y, float r, Colour a, Colour b) {
    ColourGradient grad(a, x - r * .6f, y - r, b, x + r * .55f, y + r, false);
    grad.addColour(.37, a.interpolatedWith(b, .63f));
    grad.addColour(.62, a);
    g.setGradientFill(grad);
    g.fillEllipse(x - r, y - r, 2 * r, 2 * r);
    g.setColour(ink);
    g.drawEllipse(x - r, y - r, 2 * r, 2 * r, 1.6f);
    g.setColour(cream.withAlpha(.4f));
    g.drawEllipse(x - r + 2, y - r + 2, 2 * r - 4, 2 * r - 4, 1);
}
void screw(Graphics &g, float x, float y) {
    disc(g, x, y, 6, bronze, ink);
    g.setColour(ink);
    g.drawLine(x - 3, y + 2, x + 3, y - 2, 2);
}
struct Skin final : LookAndFeel_V4 {
    void drawRotarySlider(Graphics &g, int x, int y, int w, int h, float v, float start, float end,
                          Slider &) override {
        float a = x + w * .5f, b = y + h * .5f, r = jmin(w, h) * .39f;
        for (int i = 0; i <= 32; i++) {
            float t = start + (end - start) * i / 32;
            float s = sin(t), c = -cos(t), l = r + (i % 4 ? 8 : 12);
            g.setColour(i <= v * 32 ? gold : bronze);
            g.drawLine(a + s * (r + 5), b + c * (r + 5), a + s * l, b + c * l, 2);
        }
        g.setColour(Colours::black.withAlpha(.65f));
        g.fillEllipse(a - r, b - r + 6, 2 * r, 2 * r);
        disc(g, a, b, r, Colour(0xff554536), ink);
        disc(g, a, b, r - 5, cream, Colour(0xff68492f));
        for (int i = 0; i < 180; i++) {
            float t = i * .0349066f;
            g.setColour((sin(3 * t) > 0 ? Colours::white : Colours::black)
                            .withAlpha(.14f * std::abs(std::sin(3 * t))));
            g.drawLine(a, b, a + sin(t) * (r - 7), b + cos(t) * (r - 7), 1.6f);
        }
        float t = start + v * (end - start);
        g.setColour(ink);
        g.drawLine(a + sin(t) * r * .46f, b - cos(t) * r * .46f, a + sin(t) * (r - 5), b - cos(t) * (r - 5),
                   5);
    }
    void drawButtonBackground(Graphics &g, Button &b, const Colour &, bool hover, bool down) override {
        auto r = b.getLocalBounds().toFloat().reduced(3);
        bool on = b.getToggleState() || down;
        plate(g, 1, 1, b.getWidth() - 2, b.getHeight() - 2, 6, bronze, ink);
        plate(g, r.getX() + 2, r.getY() + 2, r.getWidth() - 4, r.getHeight() - 4, 4,
              on      ? Colour(0xffffdf93)
              : hover ? cream
                      : Colour(0xffcfaf90),
              on ? Colour(0xffe78313) : bronze);
    }
    void drawButtonText(Graphics &g, TextButton &b, bool, bool) override {
        label(g, b.getButtonText(), 0, b.getHeight() * .5f, b.getWidth(), b.getHeight() < 32 ? 11 : 15, ink);
    }
};
Image reel() {
    Image img(Image::ARGB, 400, 400, true);
    Graphics g(img);
    g.addTransform(AffineTransform::scale(2));
    disc(g, 100, 100, 97, cream, Colour(0xff704d36));
    Random grain(534);
    for (int i = 0; i < 35000; i++) {
        float x = grain.nextFloat() * 190 - 95, y = grain.nextFloat() * 190 - 95;
        if (x * x + y * y > 8650)
            continue;
        g.setColour((i % 2 ? Colours::white : Colours::black).withAlpha(.085f));
        g.fillRect(x + 100, y + 100, 1.5f, .5f);
    }
    for (int i = 0; i < 3; i++) {
        Graphics::ScopedSaveState save(g);
        g.addTransform(AffineTransform::rotation(i * 2.094395f, 100, 100));
        Path window;
        window.startNewSubPath(71, 25);
        window.quadraticTo(100, 13, 129, 25);
        window.quadraticTo(136, 28, 132, 37);
        window.lineTo(118, 65);
        window.quadraticTo(100, 58, 82, 65);
        window.lineTo(68, 37);
        window.quadraticTo(64, 28, 71, 25);
        window.closeSubPath();
        g.setColour(cream);
        g.strokePath(window, PathStrokeType(3));
        g.setColour(ink);
        g.fillPath(window);
        g.reduceClipRegion(window);
        for (int k = 37; k < 85; k++) {
            g.setColour(Colour(0xff784120).withAlpha(.3f + .19f * (k % 4)));
            g.drawEllipse(100 - k, 100 - k, 2 * k, 2 * k, .8f);
        }
    }
    disc(g, 100, 100, 26, bronze, ink);
    disc(g, 100, 100, 21, ink, Colour(0xff35291f));
    disc(g, 100, 100, 9, cream, ink);
    for (int i = 0; i < 3; i++)
        screw(g, 100 + 30 * sin(i * 2.094f), 100 + 30 * cos(i * 2.094f));
    return img;
}
// All editor instances share the same lazily populated animation frames.
// The three-spoke reel repeats every third turn. Each tick advances ~3.5 degrees.
// Only the message thread accesses these images. Releasing the last editor frees them.
struct Reels {
    static constexpr int phases = 34;
    Image original = reel();
    Image cache[2][phases];
    const Image &frame(int index, bool retina) {
        auto &result = cache[int(retina)][index];
        if (!result.isValid()) {
            int width = retina ? 400 : 200;
            result = Image(Image::ARGB, width, width, true);
            Graphics g(result);
            const float spin = MathConstants<float>::twoPi * index / (3 * phases);
            g.drawImageTransformed(original, AffineTransform::rotation(spin, 200, 200).scaled(width / 400.f));
        }
        return result;
    }
};
struct SpectrumTip final : Component, TooltipClient {
    String getTooltip() override {
        const float f = 20.f * std::pow(10.f, jlimit(0, 447, getMouseXYRelative().x) / 149.f);
        return String(roundToInt(f)) + " Hz  /  Silver shows input. Amber marks measured nonlinear peaks. "
                                       "H3 and H5 are the third and fifth harmonics of a clear tone.";
    }
};
} // namespace metal
struct Panel final : AudioProcessorEditor, Timer {
    Processor &p;
    metal::Skin skin;
    Slider knobs[3];
    TextButton track{"TRACK"}, master{"MASTER"}, gain{"AUTO GAIN"}, cal{"RELEARN"};
    ComboBox quality;
    TooltipWindow tips{this, 500};
    TextButton testTone{"1 kHz test"};
    struct Help final : Component, SettableTooltipClient {};
    Help legend, inputTip, titleTip;
    metal::SpectrumTip plotTip;
    std::unique_ptr<State::SliderAttachment> links[3];
    std::unique_ptr<State::ButtonAttachment> automatic;
    std::unique_ptr<State::ComboBoxAttachment> factor;
    SharedResourcePointer<metal::Reels> reels;
    Image background;
    ba::Peaks peaks;
    ba::Probe probe;
    Path inputEnvelope;
    float projectedRate = 0;
    std::array<float, 448> projectedBins{};
    int spoolIndex = 0;
    static constexpr int N = 4096;
    dsp::FFT fft{12};
    dsp::WindowingFunction<float> win{N, dsp::WindowingFunction<float>::hann};
    float history[4][N]{}, work[2 * N]{}, bins[2][N / 2 + 1]{};
    int cursor = 0;
    float meter = 0, angle = 0;
    bool show = false, wasReady = false, visibleTrace = false;
    int silentSamples = N;
    bool wasTesting = false;
    std::array<float, 7> previewKey{};
    void resetGraph() {
        for (auto &h : history)
            std::fill_n(h, N, 0.f);
        for (auto &s : bins)
            std::fill_n(s, N / 2 + 1, 0.f);
        cursor = 0;
        silentSamples = N;
        meter = 0;
        peaks.count = 0;
        inputEnvelope.clear();
        visibleTrace = false;
    }
    Panel(Processor &proc) : AudioProcessorEditor(proc), p(proc) {
        setOpaque(true);
        setLookAndFeel(&skin);
        int indices[] = {0, 2, 3};
        String help[] = {"Drive - progressively round peaks and add harmonics",
                         "Blend the aligned dry and tape signals", "Final level after Mix"};
        for (int i = 0; i < 3; i++) {
            auto &k = knobs[i];
            addAndMakeVisible(k);
            k.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
            k.setTextBoxStyle(Slider::TextBoxBelow, false, 100, 22);
            k.setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
            k.setColour(Slider::textBoxTextColourId, metal::cream);
            k.setTooltip(help[i]);
            links[i] = std::make_unique<State::SliderAttachment>(p.state, ids[indices[i]], k);
            k.setDoubleClickReturnValue(true, i == 1 ? 100. : 0.);
            k.setTextValueSuffix(i == 2 ? " dB" : " %");
        }
        for (auto *b : {&track, &master, &gain, &cal})
            addAndMakeVisible(b);
        track.setTooltip("Multitrack - stronger saturation");
        master.setTooltip("Master - higher headroom and a softer knee");
        auto choose = [this](float value) {
            auto *a = p.state.getParameter("mode");
            a->beginChangeGesture();
            a->setValueNotifyingHost(value);
            a->endChangeGesture();
            sync();
        };
        track.onClick = [choose] { choose(0); };
        master.onClick = [choose] { choose(1); };
        gain.setClickingTogglesState(true);
        gain.setTooltip("Slow stereo-linked loudness matching");
        automatic = std::make_unique<State::ButtonAttachment>(p.state, "auto", gain);
        cal.setTooltip("Learn a new operating level from 0.75 s of active input");
        cal.onClick = [this] { p.tape.request = 0; };
        addAndMakeVisible(quality);
        quality.addItemList({"1x", "2x", "4x", "8x"}, 1);
        quality.setJustificationType(Justification::centred);
        quality.setColour(ComboBox::backgroundColourId, metal::ink);
        quality.setColour(ComboBox::outlineColourId, metal::bronze);
        quality.setTooltip("Eco / Standard / High / Mastering - higher factors reduce aliasing");
        factor = std::make_unique<State::ComboBoxAttachment>(p.state, "quality", quality);
        addAndMakeVisible(legend);
        addAndMakeVisible(inputTip);
        addAndMakeVisible(titleTip);
        addAndMakeVisible(plotTip);
        legend.setTooltip("ADDED shows prominent nonlinear peaks after Mix and gain. On music these can "
                          "include intermodulation. Only clear tones get harmonic numbers.");
        inputTip.setTooltip("INPUT shows the original sound in silver. The louder channel wins at each frequency.");
        titleTip.setTooltip("Use the 1 kHz test to see individual harmonics at your current settings.");
        addAndMakeVisible(testTone);
        testTone.setClickingTogglesState(true);
        testTone.setTooltip("Preview a 1 kHz test burst at -18 dBFS RMS. Display only. Click again for live input.");
        testTone.onClick = [this] {
            // Drop old samples without resetting the live producer's FIFO.
            p.fifo.finishedRead(p.fifo.getNumReady());
            timerCallback();
            repaint();
        };
        setResizable(true, true);
        setResizeLimits(825, 420, 1760, 896);
        getConstrainer()->setFixedAspectRatio(1100. / 560);
        setSize(1100, 560);
        sync();
        p.viewing = true;
        startTimerHz(20);
    }
    ~Panel() override {
        stopTimer();
        p.viewing = false;
        setLookAndFeel(nullptr);
    }
    void sync() {
        bool m = p.values[1]->load() > .5f;
        track.setToggleState(!m, dontSendNotification);
        master.setToggleState(m, dontSendNotification);
    }
    void resized() override {
        track.setBounds(35, 436, 99, 47);
        master.setBounds(142, 436, 104, 47);
        knobs[0].setBounds(288, 379, 180, 173);
        knobs[1].setBounds(485, 406, 148, 142);
        knobs[2].setBounds(763, 406, 148, 142);
        gain.setBounds(638, 439, 120, 42);
        quality.setBounds(946, 435, 112, 36);
        cal.setBounds(986, 497, 87, 30);
        titleTip.setBounds(575, 68, 155, 35);
        testTone.setBounds(747, 72, 100, 28);
        inputTip.setBounds(860, 68, 96, 35);
        legend.setBounds(958, 68, 115, 35);
        plotTip.setBounds(603, 110, 448, 205);
        for (auto *c : getChildren())
            if (!dynamic_cast<ResizableCornerComponent *>(c))
                c->setTransform(AffineTransform::scale(getWidth() / 1100.f));
    }
    // Map FFT bins once per sample-rate change. Use a single filled silhouette to
    // avoid stroking separate paths for every bin, especially on Retina displays.
    void projectInput(float rate) {
        if (projectedRate != rate) {
            projectedRate = rate;
            for (int i = 0; i < int(projectedBins.size()); ++i)
                projectedBins[i] = (N * 20.f / rate) * std::pow(10.f, i / 149.f);
        }
        inputEnvelope.clear();
        inputEnvelope.preallocateSpace(3 * 452);
        inputEnvelope.startNewSubPath(603, 315);
        int first = int(projectedBins[0]) + 1, end = 603;
        for (float bin : projectedBins) {
            if (!(bin < N * .5f))
                break;
            int k = int(bin);
            float v = bins[0][k] + (bin - k) * (bins[0][k + 1] - bins[0][k]);
            for (int j = first; j <= k; j++)
                v = jmax(v, bins[0][j]);
            first = k + 1;
            inputEnvelope.lineTo(float(end++), yForDb(Decibels::gainToDecibels(v)));
        }
        inputEnvelope.lineTo(float(end - 1), 315);
        inputEnvelope.closeSubPath();
    }
    static int segments(float value) {
        return jlimit(0, 7, int(std::ceil(value * 7.f - .2f)));
    }
    void timerCallback() override {
        sync();
        const float rate = p.rate.load();
        const int oldMeter = segments(meter);
        const bool wasVisible = visibleTrace, previouslyOn = show;
        const bool test = testTone.getToggleState();
        const bool transition = test != wasTesting;
        if (transition) {
            resetGraph();
            wasTesting = test;
        }
        bool repaintTrace = transition;
        show = p.values[0]->load() > 0 && p.values[2]->load() > 0;
        int a, n, b, k;
        p.fifo.prepareToRead(p.fifo.getNumReady(), a, n, b, k);
        const int frames = n + k;
        float x = 0, y = 0;
        if (!test) {
            for (int j = 0; j < frames; j++) {
                const auto &f = p.scope[j < n ? a + j : b + j - n];
                for (int c = 0; c < 2; c++) {
                    history[c][cursor] = f.input[c];
                    history[c + 2][cursor] = show ? f.added[c] : 0.f;
                    x += f.input[c] * f.input[c];
                    y += f.added[c] * f.added[c];
                }
                cursor = (cursor + 1) % N;
            }
        }
        p.fifo.finishedRead(frames);
        if (test) {
            std::array<float, 7> key{};
            for (int i = 0; i < 6; ++i)
                key[i] = p.values[i]->load();
            key[6] = rate;
            if (transition || previewKey != key) {
                probe.update(p, bins, meter);
                previewKey = key;
                repaintTrace = visibleTrace = true;
            }
        } else {
            float target = x > 1.e-9f ? jlimit(0.f, 1.f, 1 + std::log10(y / x + 1.e-10f) / 6) : 0;
            meter = show ? meter + (target - meter) * (target > meter ? .78f : .2f) : 0;
            if (previouslyOn && !show)
                for (int i = 2; i < 4; i++)
                    std::fill_n(history[i], N, 0.f);
            silentSamples = x + y > 0.f ? 0 : jmin(N, silentSamples + frames);
            // Drain history through the last sample, then decay and stop analysis.
            const bool active = frames && silentSamples < N;
            visibleTrace = false;
            if (active || wasVisible) {
                for (int s = 0; s < (show ? 2 : 1); s++) {
                    for (auto &v : bins[s])
                        v *= .68f;
                    if (active) {
                        for (int c = 0; c < p.getTotalNumInputChannels(); c++) {
                            auto *h = history[s * 2 + c];
                            std::copy(h + cursor, h + N, work);
                            std::copy(h, h + cursor, work + N - cursor);
                            win.multiplyWithWindowingTable(work, N);
                            fft.performFrequencyOnlyForwardTransform(work, true);
                            for (int j = 0; j <= N / 2; j++)
                                bins[s][j] = jmax(bins[s][j], work[j] * (2.f / N));
                        }
                    }
                    visibleTrace |= *std::max_element(std::begin(bins[s]), std::end(bins[s])) > 1.e-5f;
                }
            }
        }
        if (!show) {
            meter = 0;
            if (previouslyOn || (test && repaintTrace))
                std::fill_n(bins[1], N / 2 + 1, 0.f);
        }
        repaintTrace |= !test && (visibleTrace || wasVisible);
        if (repaintTrace && visibleTrace && rate > 0) {
            projectInput(rate);
            if (show)
                peaks.update(bins[0], bins[1], rate);
        } else if (!visibleTrace && wasVisible) {
            inputEnvelope.clear();
        }
        if (!show || !visibleTrace) {
            peaks.count = 0;
            peaks.fundamental = 0;
        }
        const bool spin = p.playing && frames;
        if (spin) {
            spoolIndex = (spoolIndex + 1) % metal::Reels::phases;
            angle = spoolIndex * MathConstants<float>::twoPi / (3 * metal::Reels::phases);
        }
        float scale = getWidth() / 1100.f;
        auto dirty = [&](int x, int y, int w, int h) {
            repaint(Rectangle<float>(float(x), float(y), float(w), float(h))
                        .transformedBy(AffineTransform::scale(scale))
                        .getSmallestIntegerContainer());
        };
        if (repaintTrace)
            dirty(600, 107, 454, 211);
        if (oldMeter != segments(meter))
            dirty(240, 153, 85, 26);
        if (spin) {
            dirty(38, 63, 198, 198);
            dirty(328, 63, 198, 198);
        }
        bool ready = p.tape.learned.load() > 0;
        if (ready == wasReady)
            return;
        wasReady = ready;
        repaint(int(getWidth() * .82f), int(getHeight() * .85f), int(getWidth() * .18f),
                int(getHeight() * .15f));
    }
    void spectrum(Graphics &g) {
        using namespace metal;
        plate(g, 555, 58, 522, 285, 12, Colour(0xff181719), Colour(0xff070708));
        label(g, "HARMONICS", 579, 86, 147, 20);
        g.setColour(Colours::silver);
        g.fillRect(872, 81, 10, 10);
        g.setColour(gold);
        g.fillRect(964, 81, 10, 10);
        label(g, "INPUT", 859, 86, 98, 14, Colours::silver);
        label(g, "ADDED", 954, 86, 107, 14, gold);
        auto xx = [](float hz) { return 603.f + 149.f * std::log10(hz / 20.f); };
        for (int i = 0; i <= 5; i++) {
            float yy = 110 + 41 * i;
            g.setColour(Colours::white.withAlpha(.15f));
            g.drawHorizontalLine(int(yy), 603, 1050);
            label(g, String(-20 * i), 561, yy, 40, 12, Colours::silver);
        }
        for (int f : {20,  30,  40,  50,   60,   70,   80,   90,   100,  200,  300,  400,  500,   600,
                      700, 800, 900, 1000, 2000, 3000, 4000, 5000, 6000, 7000, 8000, 9000, 10000, 20000}) {
            bool main = f == 20 || f == 100 || f == 1000 || f >= 10000;
            g.setColour(Colours::white.withAlpha(main ? .24f : .07f));
            g.drawVerticalLine(int(xx(f)), 110, 315);
            if (main)
                label(g, f >= 1000 ? String(f / 1000) + "k" : String(f), xx(f) - 20, 328, 40, 13);
        }
    }
    static float yForDb(float dB) {
        return 110.f - 2.05f * jlimit(-100.f, 0.f, dB);
    }
    void traces(Graphics &g) {
        using namespace metal;
        if (!visibleTrace)
            return;
        Graphics::ScopedSaveState clip(g);
        g.reduceClipRegion(601, 108, 452, 208);
        g.setColour(Colour(0x729fa5ae));
        g.fillPath(inputEnvelope);
        // Never draw a connected residual spectrum. Each needle terminates at
        // the measured peak level, with a small cap to locate it against the grid.
        for (int i = 0; i < peaks.count; ++i) {
            const auto &peak = peaks.items[i];
            if (peak.hz < 20.f || peak.hz > 20000.f || peak.db <= -100.f)
                continue;
            float x = 603.f + 149.f * std::log10(peak.hz / 20.f);
            float y = yForDb(peak.db);
            g.setColour(Colour(0x31ff9900));
            g.fillRect(x - 2.35f, y, 4.7f, 315.f - y);
            g.setColour(gold);
            g.fillRect(x - .75f, y, 1.5f, 315.f - y);
            g.setColour(Colour(0xffffdb8c));
            g.fillRect(x - 1.65f, y - .7f, 3.3f, 1.5f);
            if (peak.harmonic > 1 && peak.harmonic <= 9)
                label(g, "H" + String(peak.harmonic), jlimit(603.f, 1026.f, x - 12.f),
                      jmax(116.f, y - 9.f), 24.f, 11.f, gold);
        }
    }
    void backdrop(Graphics &g) {
        using namespace metal;
        g.fillAll(ink);
        plate(g, 3, 3, 1094, 554, 12, Colour(0xff453932), ink);
        plate(g, 44, 6, 1012, 42, 5, cream, Colour(0xff89674e));
        plate(g, 454, 10, 192, 34, 10, Colour(0xffd4b595), bronze);
        for (int x : {174, 786})
            for (int y : {16, 26, 36})
                plate(g, x, y, 140, 4, 2, ink, ink);
        label(g, "BA TAPE II", 456, 27, 188, 21, ink);
        screw(g, 470, 27);
        screw(g, 630, 27);
        plate(g, 22, 55, 521, 293, 15, Colour(0xff2a211c), Colour(0xff100e0e));
        plate(g, 550, 54, 531, 294, 15, bronze, ink);
        spectrum(g);
        plate(g, 7, 354, 1086, 198, 10, Colour(0xff463b34), Colour(0xff1e1917));
        for (int y = 6; y < 552; y += 2)
            if (y < 49 || y > 356) {
                g.setColour(Colours::white.withAlpha(.012f * (1 + (y * 37) % 4)));
                g.drawHorizontalLine(y, 46, 1054);
            }
        for (int x : {23, 1077})
            for (int y : {25, 372, 533})
                screw(g, x, y);
        for (int x : {269, 920}) {
            g.setColour(bronze);
            g.drawVerticalLine(x, 392, 527);
        }
        g.setColour(Colour(0xffac6327));
        g.drawLine(65, 218, 153, 308, 5);
        g.drawLine(153, 308, 410, 308, 5);
        g.drawLine(410, 308, 499, 218, 5);
        for (int x : {137, 427}) {
            g.setColour(Colours::black.withAlpha(.6f));
            g.fillEllipse(x - 95, 73, 192, 192);
        }
        for (int x : {156, 408}) {
            disc(g, x, 293, 21, cream, ink);
            disc(g, x, 293, 10, bronze, ink);
        }
        plate(g, 193, 274, 178, 38, 9, cream, Colour(0xff72533e));
        for (int x : {216, 282, 348})
            screw(g, x, 293);
        for (int x : {229, 271, 313})
            plate(g, x, 313, 22, 15, 3, bronze, ink);
        label(g, "SATURATION", 227, 142, 111, 12);
        plate(g, 243, 155, 79, 21, 5, ink, ink);
        label(g, "DRIVE", 318, 374, 120, 18);
        label(g, "MIX", 499, 397, 120, 16);
        label(g, "OUTPUT", 777, 397, 120, 16);
        label(g, "QUALITY", 942, 406, 120, 16);
    }
    void paint(Graphics &g) override {
        using namespace metal;
        float scale = getWidth() / 1100.f;
        float dpi = g.getInternalContext().getPhysicalPixelScaleFactor();
        int w = roundToInt(getWidth() * dpi);
        if (background.getWidth() != w) {
            background = Image(Image::RGB, w, roundToInt(getHeight() * dpi), false);
            Graphics base(background);
            base.addTransform(AffineTransform::scale(scale * dpi));
            backdrop(base);
        }
        g.drawImage(background, getLocalBounds().toFloat());
        g.addTransform(AffineTransform::scale(scale));
        if (g.clipRegionIntersects({600, 107, 454, 211}))
            traces(g);
        for (int x : {137, 427})
            if (g.clipRegionIntersects({x - 98, 63, 196, 198}))
                g.drawImage(reels->frame(spoolIndex, scale * dpi > 1.05f),
                            Rectangle<float>(x - 100.f, 62, 200, 200));
        if (g.clipRegionIntersects({240, 153, 85, 26})) {
            for (int i = 0; i < 7; i++) {
                g.setColour(meter * 7 > i + .2f ? gold : Colour(0xff4a2f19));
                g.fillRoundedRectangle(248.f + i * 10, 160, 8, 11, 2);
            }
        }
        if (!g.clipRegionIntersects({924, 497, 64, 30}))
            return;
        bool ready = p.tape.learned.load() > 0;
        g.setColour(ready ? gold : bronze);
        g.fillEllipse(928, 507, 8, 8);
        label(g, ready ? "SET" : "LEARN", 936, 511, 50, 11);
    }
};
