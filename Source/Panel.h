#pragma once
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
} // namespace metal
struct Panel final : AudioProcessorEditor, Timer {
    Processor &p;
    metal::Skin skin;
    Slider knobs[3];
    TextButton track{"TRACK"}, master{"MASTER"}, gain{"AUTO GAIN"}, cal{"RELEARN"};
    ComboBox quality;
    TooltipWindow tips{this, 500};
    Label legend;
    std::unique_ptr<State::SliderAttachment> links[3];
    std::unique_ptr<State::ButtonAttachment> automatic;
    std::unique_ptr<State::ComboBoxAttachment> factor;
    Image spool = metal::reel(), background;
    static constexpr int N = 4096;
    dsp::FFT fft{12};
    dsp::WindowingFunction<float> win{N, dsp::WindowingFunction<float>::hann};
    float history[4][N]{}, work[2 * N]{}, bins[2][N / 2 + 1]{};
    int cursor = 0;
    float meter = 0, angle = 0;
    bool show = false, wasReady = false;
    Panel(Processor &proc) : AudioProcessorEditor(proc), p(proc) {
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
        legend.setTooltip("ADDED is the nonlinear residual after Mix and gain. It includes changes at "
                          "existing frequencies and intermodulation.");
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
        legend.setBounds(958, 68, 115, 35);
        for (auto *c : getChildren())
            if (!dynamic_cast<ResizableCornerComponent *>(c))
                c->setTransform(AffineTransform::scale(getWidth() / 1100.f));
    }
    void timerCallback() override {
        sync();
        int a, n, b, k;
        p.fifo.prepareToRead(p.fifo.getNumReady(), a, n, b, k);
        float x = 0, y = 0;
        for (int j = 0; j < n + k; j++) {
            auto f = p.scope[j < n ? a + j : b + j - n];
            for (int c = 0; c < 2; c++) {
                history[c][cursor] = f.input[c];
                history[c + 2][cursor] = f.added[c];
                x += f.input[c] * f.input[c];
                y += f.added[c] * f.added[c];
            }
            cursor = (cursor + 1) % N;
        }
        p.fifo.finishedRead(n + k);
        show = p.values[0]->load() > 0 && p.values[2]->load() > 0;
        float target = x > 1.e-9f ? jlimit(0.f, 1.f, 1 + std::log10(y / x + 1.e-10f) / 6) : 0;
        meter = show ? meter + (target - meter) * (target > meter ? .78f : .2f) : 0;
        if (!show)
            for (int i = 2; i < 4; i++)
                std::fill_n(history[i], N, 0.f);
        for (int s = 0; s < 2; s++) {
            for (auto &v : bins[s])
                v *= s && !show ? 0 : .68f;
            if ((s && !show) || !(n + k))
                continue;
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
        if (p.playing && n + k)
            angle = std::fmod(angle + .061f, MathConstants<float>::twoPi);
        float scale = getWidth() / 1100.f;
        auto dirty = [&](int x, int y, int w, int h) {
            repaint(Rectangle<float>(float(x), float(y), float(w), float(h))
                        .transformedBy(AffineTransform::scale(scale))
                        .getSmallestIntegerContainer());
        };
        dirty(600, 107, 454, 211);
        dirty(240, 153, 85, 26);
        if (p.playing && n + k) {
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
    void traces(Graphics &g) {
        using namespace metal;
        float scale = N / p.rate.load();
        for (int s = 0; s <= (show ? 1 : 0); s++) {
            Path trace;
            float prev = 20 * scale;
            for (int i = 0; i <= 447; i++) {
                float bin = 20 * scale * std::pow(10.f, i / 149.f);
                if (!(bin < N * .5f)) // interpolation reads the next FFT bin
                    break;
                int k = int(bin);
                float v = bins[s][k] + (bin - k) * (bins[s][k + 1] - bins[s][k]);
                for (int j = int(prev) + 1; j <= k; j++)
                    v = jmax(v, bins[s][j]);
                prev = bin;
                float h = 110 - 2.05f * jlimit(-100.f, 0.f, Decibels::gainToDecibels(v));
                if (i == 0)
                    trace.startNewSubPath(603, h);
                else
                    trace.lineTo(603 + i, h);
            }
            Colour col = s ? gold : Colours::silver;
            g.setColour(col);
            g.strokePath(trace, PathStrokeType(1.3f));
            trace.lineTo(1050, 315);
            trace.lineTo(603, 315);
            trace.closeSubPath();
            g.setGradientFill(
                ColourGradient(col.withAlpha(.52f), 600, 110, col.withAlpha(.04f), 600, 315, false));
            g.fillPath(trace);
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
        label(g, "BA  TAPE", 456, 27, 188, 23, ink);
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
            if (g.clipRegionIntersects({x - 98, 63, 196, 198})) {
                g.drawImageTransformed(
                    spool, AffineTransform::scale(.5f).rotated(angle, 100, 100).translated(x - 100.f, 62));
            }
        for (int i = 0; i < 7; i++) {
            g.setColour(meter * 7 > i + .2f ? gold : Colour(0xff4a2f19));
            g.fillRoundedRectangle(248.f + i * 10, 160, 8, 11, 2);
        }
        bool ready = p.tape.learned.load() > 0;
        g.setColour(ready ? gold : bronze);
        g.fillEllipse(928, 507, 8, 8);
        label(g, ready ? "SET" : "LEARN", 936, 511, 50, 11);
    }
};
