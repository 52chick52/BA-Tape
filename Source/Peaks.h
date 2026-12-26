#pragma once
#include "Tape.h"
#include <juce_dsp/juce_dsp.h>
#include <memory>

namespace ba {
// Editor-only peak picking. Bins contain the actual input and gain-matched
// nonlinear difference. Never generate peaks from the integer series itself.
struct Peaks {
    struct Peak {
        float hz = 0, db = -100;
        int harmonic = 0;
    };
    static constexpr int size = 4096, limit = 14;
    Peak items[limit]{};
    int count = 0;
    float fundamental = 0;

    static float centre(const float *s, int k) {
        // Parabolic interpolation in log amplitude, bounded to this bin.
        float l = std::log(std::max(1.e-15f, s[k - 1]));
        float m = std::log(std::max(1.e-15f, s[k]));
        float r = std::log(std::max(1.e-15f, s[k + 1]));
        float curvature = l + r - 2 * m;
        return k + (curvature < -1.e-6f ? std::clamp(.5f * (l - r) / curvature, -.5f, .5f) : 0);
    }

    void update(const float *input, const float *added, float rate) {
        count = 0;
        fundamental = 0;
        if (!(rate > 0))
            return;
        const float step = rate / size;
        const int last = std::min(size / 2 - 1, int(20000.f / step + .5f));
        if (last < 3)
            return;
        int main = 1;
        float inputEnergy = 0, deltaEnergy = 0, top = 0;
        for (int k = 1; k <= last; ++k) {
            if (input[k] > input[main])
                main = k;
            inputEnergy += input[k] * input[k];
            deltaEnergy += added[k] * added[k];
            top = std::max(top, added[k]);
        }
        if (!(inputEnergy > 1.e-12f))
            return;
        float local = 0;
        for (int k = std::max(1, main - 3); k <= std::min(last, main + 3); ++k)
            local += input[k] * input[k];
        // Only label harmonics when virtually all the input power is in
        // one resolved tone. Music can contain unrelated notes and IMD.
        if (main >= 3 && main < last && local > .9995f * inputEnergy)
            fundamental = step * centre(input, main);
        if (!(top > 1.e-5f))
            return;
        const float floor = std::max(1.e-5f, top * .0005f);
        const float ratio = std::sqrt(deltaEnergy / inputEnergy);
        for (int k = 1; k <= last; ++k) {
            float v = added[k];
            if (v <= floor || v <= added[k - 1] || v < added[k + 1])
                continue;
            if (fundamental > 0) {
                if (k <= main + 2 || v < 1.4f * input[k])
                    continue;
            } else {
                // Suppress bins that merely trace the input spectrum. Rank
                // prominent residual maxima, without assigning note names.
                if (v < input[k] * ratio * 1.2f)
                    continue;
                if (k > 2 && k + 2 <= last && v < .63f * (added[k - 2] + added[k + 2]))
                    continue;
            }
            float hz = step * centre(added, k);
            if (hz < 20 || hz > 20000)
                continue;
            int harmonic = 0;
            if (fundamental > 0) {
                harmonic = int(hz / fundamental + .5f);
                if (harmonic < 2 || harmonic > 35 ||
                    std::abs(hz - harmonic * fundamental) > step * (.65f + .025f * harmonic))
                    continue;
            }
            const float db = 20.f * std::log10(v);
            Peak peak{hz, db, harmonic};
            if (count && hz < items[count - 1].hz * 1.11f) {
                if (db > items[count - 1].db)
                    items[count - 1] = peak;
                continue;
            }
            if (count == limit) {
                int quiet = 0;
                for (int j = 1; j < count; ++j)
                    if (items[j].db < items[quiet].db)
                        quiet = j;
                if (db <= items[quiet].db)
                    continue;
                for (int j = quiet; j + 1 < count; ++j)
                    items[j] = items[j + 1];
                --count;
            }
            items[count++] = peak;
        }
    }
};

// A silent, repeatable editor experiment. It has its own audio, tape state,
// calibration and FFT. Never inject a test signal into the host or its FIFO.
class Probe {
    static constexpr int n = Peaks::size, warm = 1024;
    struct Experiment {
        Tape tape;
        juce::dsp::FFT transform{12};
        juce::dsp::WindowingFunction<float> hann{n, juce::dsp::WindowingFunction<float>::hann};
        float source[n + warm]{}, render[n + warm]{}, work[2][2 * n]{}, bins[2][n / 2 + 1]{};
        float meter = 0;
        float rate = 0;
        std::array<float, 6> last{};
        void measure(float sr, const std::array<float, 6> &parameters) {
            if (rate == sr && last == parameters)
                return;
            juce::ScopedNoDenormals guard;
            if (rate != sr) {
                rate = sr;
                tape.prepare(sr);
                for (int i = 0; i < n + warm; ++i)
                    source[i] = .17803894f * float(std::sin(6283.185307179586 * i / sr));
            }
            last = parameters;
            tape.reset();
            tape.request.store(1.f);
            Params settings{last[0] * .01f, last[1], last[2] * .01f, last[3], last[4], int(last[5])};
            std::copy_n(source, n + warm, render);
            float *mono = render;
            float x = 0, y = 0;
            int i = -warm;
            tape.run(&mono, 1, n + warm, settings, [&](Frame f) {
                if (i >= 0) {
                    work[0][i] = f.input[0];
                    work[1][i] = f.added[0];
                    x += f.input[0] * f.input[0];
                    y += f.added[0] * f.added[0];
                }
                ++i;
            });
            meter = x > 0 ? std::clamp(1.f + std::log10(y / x + 1.e-10f) / 6, 0.f, 1.f) : 0;
            for (int s = 0; s < 2; ++s) {
                hann.multiplyWithWindowingTable(work[s], n);
                transform.performFrequencyOnlyForwardTransform(work[s], true);
                for (int k = 0; k <= n / 2; ++k)
                    bins[s][k] = work[s][k] * (2.f / n);
            }
        }
    };
    std::unique_ptr<Experiment> engine;
  public:
    template <typename ProcessorType>
    void update(ProcessorType &p, float (&bins)[2][n / 2 + 1], float &meter) {
        if (!engine)
            engine = std::make_unique<Experiment>();
        std::array<float, 6> settings;
        for (int i = 0; i < 6; ++i)
            settings[i] = p.values[i]->load();
        float sr = p.rate.load();
        engine->measure(sr > 0 ? sr : 48000.f, settings);
        for (int s = 0; s < 2; ++s)
            std::copy_n(engine->bins[s], n / 2 + 1, bins[s]);
        meter = engine->meter;
    }
};
} // namespace ba
