#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <atomic>
#if defined(__SSE2__)
#include <emmintrin.h>
#endif
namespace ba {
constexpr int latency = 40;
struct Params {
    float drive = 0, master = 0, mix = 1, output = 0, automatic = 1;
    int quality = 1;
};
struct Ramp {
    float v = 0, target = 0, step = 0;
    int left = 0;
    void set(float t, int n) {
        if (!n) {
            v = target = t;
            left = 0;
        } else if (t != target) {
            target = t;
            left = n;
            step = (t - v) / n;
        }
    }
    float next() {
        if (left && --left)
            v += step;
        else
            v = target;
        return v;
    }
};
struct Kernel {
    static constexpr int taps(int q) { return 17 + 8 * q; }
    float h[8][41]{}, decimate[8][41]{};
    void init(int q) {
        const int factor = 1 << q, n = taps(q), r = n / 2;
        for (int p = 0; p < factor; p++) {
            double sum = 0;
            for (int k = 0; k < n; k++) {
                double x = k - r + double(p) / factor, a = 3.141592653589793 * x;
                double w = std::abs(x) > r ? 0 : .42 + .5 * cos(a / r) + .08 * cos(2 * a / r);
                sum += h[p][k] = float(w * (x == 0 ? 1 : sin(a) / a));
            }
            for (int k = 0; k < n; k++)
                h[p][k] /= float(sum);
            // Phase p records sample n-r+p/factor. The ADAA midpoint
            // lags by half a high-rate sample. Include this in the
            // synthesis kernel to keep the combined delay at 2*r.
            for (int k = 0; k < n; k++) {
                double x = k - r - (p - .5) / factor, a = 3.141592653589793 * x;
                decimate[p][k] =
                    std::abs(x) > r
                        ? 0
                        : float((.42 + .5 * cos(a / r) + .08 * cos(2 * a / r)) * sin(.93 * a) / a);
            }
        }
    }
};
struct Model {
    float field, hf, lf, memory, knee, depth, relax, dcRate, firstWeight;
};
struct Channel {
    // A small offset models asymmetry in the record path. The primitive
    // below subtracts its quiescent value and restores unity small-signal slope.
    static constexpr float bias = .028f;
    static constexpr float rest = 1.0003919232f; // sqrt(1 + bias^2)
    float dry[64]{}, low = 0, mid = 0, mag = 0, prev = 0, root = rest, last = 0, soft = 1;
    float dc = 0, previousDomain = 0;
    float record[128]{}, delta[8][128]{}, pad[64]{};
    float lfState = 0, playback = 0, preDry = 0, preWet = 0;
    // Each phase contains 4k + 1 taps. Sum in the original four-lane
    // order so the accelerated path preserves the existing FIR response.
    template <int N> static float dot(const float *a, const float *b) {
        constexpr int n = N;
        static_assert((N - 1) % 4 == 0);
#if defined(__SSE2__)
        // Read the newest scalar separately to avoid a store-forwarding stall.
        auto rest = _mm_slli_si128(_mm_castps_si128(_mm_loadu_ps(b + 1)), 4);
        auto start = _mm_move_ss(_mm_castsi128_ps(rest), _mm_load_ss(b));
        auto sum = _mm_mul_ps(start, _mm_loadu_ps(a));
        for (int i = 4; i < n - 1; i += 4)
            sum = _mm_add_ps(sum, _mm_mul_ps(_mm_loadu_ps(a + i), _mm_loadu_ps(b + i)));
        alignas(16) float lane[4];
        _mm_store_ps(lane, sum);
        return (lane[0] + lane[1]) + (lane[2] + lane[3]) + a[n - 1] * b[n - 1];
#else
        float s0 = 0, s1 = 0, s2 = 0, s3 = 0;
        for (int i = 0; i < n - 1; i += 4) {
            s0 += a[i] * b[0];
            s1 += a[i + 1] * b[1];
            s2 += a[i + 2] * b[2];
            s3 += a[i + 3] * b[3];
            b += 4;
        }
        return (s0 + s1) + (s2 + s3) + a[n - 1] * b[0];
#endif
    }
    template <int Q>
    float process(float x, int pos, const Kernel &f, const Model &m, float bass, float treble) {
        constexpr int factor = 1 << Q, taps = Kernel::taps(Q);
        low += bass * (x - low);
        mid += treble * (x - mid);
        float u = x + m.hf * (x - mid) + m.lf * low;
        int j = 63 - pos;
        record[j] = record[j + 64] = u;
        float y = 0;
        for (int p = 0; p < factor; p++) {
            float a = factor == 1 ? u : dot<taps>(f.h[p], record + j);
            // Relaxing remanence in the effective field. Subtract the
            // unit-slope branch before decimation to keep dry phase exact.
            float memoryGain = 1 - m.memory * mag * mag;
            float z = a * m.field * memoryGain;
            float biased = z + bias;
            float r = std::sqrt(1 + biased * biased);
            // Rationalised first antiderivative differences for both knees.
            float r2 = std::sqrt(1 + .25f * z * z);
            float first = ((z + prev + 2 * bias) / (r + root) - bias / rest);
            float d = m.firstWeight * first + (z + prev) * (m.knee / (r2 + soft) - .5f);
            // Keep a bounded magnetic state. Motion away from equilibrium
            // unpins domains. On reversal the state initially only relaxes.
            float domain = first;
            float gap = domain - mag;
            float motion = std::max(0.f, (domain - previousDomain) * gap);
            mag += (m.relax + .16f * motion) * gap;
            previousDomain = domain;
            root = r;
            prev = z;
            soft = r2;
            if (factor == 1) {
                float current = d;
                d = .5f * (d + last);
                last = current;
            }
            float residual = d * m.depth / (m.field * memoryGain);
            if (factor == 1)
                y = residual;
            else {
                delta[p][j] = delta[p][j + 64] = residual;
                y += dot<taps>(f.decimate[p], delta[p] + j);
            }
        }
        float shelf = m.hf * (1 - treble);
        float decoded =
            (y / factor + shelf * playback - m.lf * (1 - bass) * lfState) / (1 + shelf + m.lf * bass);
        lfState += bass * (decoded - lfState);
        playback += treble * (decoded - playback);
        // Reject only the offset in the nonlinear residual. Dry samples
        // and the time-aligned reference never pass through a high-pass.
        dc += m.dcRate * (decoded - dc);
        pad[pos] = decoded - dc;
        return pad[(pos + 64 - latency + (factor == 1 ? 1 : taps - 1)) & 63];
    }
};
struct Frame {
    float input[2]{}, added[2]{};
};
class Tape {
    Kernel bank[4];
    Channel ch[2];
    Ramp drive, mix, master, out, automatic, trim, fade;
    int pos = 0, q = 1, slew = 0, window = 0, count = 0, active = 0, hold = 0;
    double sum = 0, energy = 0, ref = 0, wet = 0;
    float dcRate = 0, bass = 0, treble = 0, weight = 0, relax[4]{}, smooth = 0, correction = 1, goal = 1;
    bool first = true, sleeping = true;
    Model modelFor(float d, float m, float cal) const {
        float intensity = d * d;
        return {cal * (.64f + d * (6.3f - 5.25f * m) + intensity * (7.f - 4.51f * m)),
                d * (.035f - .045f * m),
                d * (-.29f + .04f * m),
                d * (.110f - .065f * m),
                .18f + .58f * m,
                d * (1.85f - .91f * d) * (1 - .435f * m),
                relax[q], dcRate, (.82f - .58f * m) * (Channel::rest * Channel::rest * Channel::rest)};
    }
    void learn(float power) {
        sum += power;
        if (++count < window)
            return;
        if (sum > window * 1.e-6) {
            energy += sum;
            if (++active >= 75) {
                float g = std::clamp(.12589254f / std::sqrt(float(energy / (active * window))),
                                     .0630957f, 15.84893f);
                learned.store(g);
                trim.set(g, slew * 16);
            }
        }
        sum = 0;
        count = 0;
    }

    template <int Q>
    void apply(float *const *data, int i, int channels, const Model &model, Frame &frame, float ag,
               float matchDepth, float blend, float g) {
        float a = 0, b = 0;
        for (int c = 0; c < channels; c++) {
            auto &v = ch[c];
            float x = frame.input[c], r = v.process<Q>(data[c][i], pos, bank[Q], model, bass, treble);
            frame.added[c] = r;
            float y = x + r;
            float dx = x + .55f * (x - v.preDry), dy = y + .55f * (y - v.preWet);
            v.preDry += weight * (x - v.preDry);
            v.preWet += weight * (y - v.preWet);
            a += dx * dx;
            b += dy * dy;
        }
        ref += smooth * (a - ref);
        wet += smooth * (b - wet);
        if (!(pos & 31) && ref > 1.e-7 && wet > 1.e-10)
            goal = std::clamp(float(std::sqrt(ref / wet)), .5f, 6.f);
        correction += smooth * (goal - correction);
        float match = 1 + ag * (correction - 1) * matchDepth;
        for (int c = 0; c < channels; c++) {
            float x = frame.input[c];
            // Reference is x through identical gain and linear bypass.
            frame.added[c] *= blend * match;
            data[c][i] = g * (x * (1 + blend * (match - 1)) + frame.added[c]);
            frame.added[c] *= g;
        }
    }
    // Fixed controls are by far the most common case during playback.
    // Derive the model once per buffer and specialise the filter and layout.
    template <int C, int Q, class Sink> void render(float *const *data, int samples, Sink &sink) {
        const Model model = modelFor(drive.v, master.v, trim.v);
        const float matchDepth = std::min(1.f, drive.v * 10);
        const float blend = mix.v * std::min(1.f, drive.v * 25);
        const float g = out.v, ag = automatic.v;
        for (int i = 0; i < samples; i++) {
            Frame frame;
            for (int c = 0; c < C; c++) {
                ch[c].dry[pos] = data[c][i];
                frame.input[c] = ch[c].dry[(pos + 64 - latency) & 63];
            }
            apply<Q>(data, i, C, model, frame, ag, matchDepth, blend, g);
            sink(frame);
            pos = (pos + 1) & 63;
        }
    }
    template <int C, class Sink> void steady(float *const *data, int samples, Sink &sink) {
        switch (q) {
        case 0:
            render<C, 0>(data, samples, sink);
            break;
        case 1:
            render<C, 1>(data, samples, sink);
            break;
        case 2:
            render<C, 2>(data, samples, sink);
            break;
        case 3:
            render<C, 3>(data, samples, sink);
            break;
        }
    }

  public:
    std::atomic<float> learned{0}, request{-1};
    void prepare(double rate) {
        slew = int(rate * .02);
        window = int(rate * .01);
        auto pole = [rate](double hz) { return float(1 - exp(-6.28318530718 * hz / rate)); };
        dcRate = pole(4);
        bass = pole(155);
        treble = pole(3200);
        weight = pole(1500);
        smooth = float(1 - exp(-1 / (rate * .45)));
        for (int i = 0; i < 4; i++) {
            bank[i].init(i);
            relax[i] = pole(510.0 / (1 << i));
        }
        reset();
    }
    void reset() {
        for (auto &c : ch)
            c = {};
        first = sleeping = true;
        pos = hold = count = active = 0;
        sum = energy = ref = wet = 0;
        goal = correction = 1;
    }
    template <class Sink> void run(float *const *data, int channels, int samples, Params t, Sink sink) {
        float recall = request.load() < 0 ? -1 : request.exchange(-1);
        if (recall >= 0) {
            learned.store(recall);
            active = count = 0;
            energy = sum = 0;
            if (recall > 0)
                trim.set(recall, first ? 0 : slew * 12);
        }
        bool learning = learned.load() == 0;
        int n = first ? 0 : slew;
        if (first) {
            q = t.quality;
            fade.set(1, 0);
            trim.set(learning ? 1.f : learned.load(), 0);
            first = false;
        }
        drive.set(t.drive, n);
        mix.set(t.mix, n);
        master.set(t.master, n);
        out.set(t.output == 0.f ? 1.f : std::pow(10.f, t.output * .05f), n);
        automatic.set(t.automatic, n);
        fade.set(q == t.quality ? 1 : 0, slew);
        // Keep learning, fades, retuning and automation on the per-sample path.
        // Only the stable path may cache the controls and skip calibration.
        const bool moving = drive.left || master.left || out.left || automatic.left || trim.left ||
                            mix.left || fade.left || hold || q != t.quality;
        const bool dry = !(drive.v > 0 && mix.v > 0);
        if (!learning && !moving && sleeping == dry) {
            if (sleeping) {
                const float g = out.v;
                for (int i = 0; i < samples; i++) {
                    Frame frame;
                    for (int c = 0; c < channels; c++) {
                        ch[c].dry[pos] = data[c][i];
                        frame.input[c] = ch[c].dry[(pos + 64 - latency) & 63];
                        data[c][i] = frame.input[c] * g;
                    }
                    sink(frame);
                    pos = (pos + 1) & 63;
                }
            } else if (channels == 1)
                steady<1>(data, samples, sink);
            else
                steady<2>(data, samples, sink);
            return;
        }
        for (int i = 0; i < samples; i++) {
            if (fade.v == 0 && q != t.quality) {
                q = t.quality;
                sleeping = true;
                hold = latency;
                fade.set(1, slew);
            }
            float d = drive.next(), m = master.next(), g = out.next(), ag = automatic.next(),
                  cal = trim.next();
            float blend = mix.next() * (hold ? 0 : fade.next()) * std::min(1.f, d * 25);
            if (hold)
                --hold;
            float power = 0;
            Frame frame;
            for (int c = 0; c < channels; c++) {
                float x = data[c][i];
                power += x * x;
                ch[c].dry[pos] = x;
                frame.input[c] = ch[c].dry[(pos + 64 - latency) & 63];
            }
            if (learning) {
                learn(power / channels);
                if (active >= 75)
                    learning = false;
            }
            bool on = d > 0 && mix.v > 0;
            if (on && sleeping) {
                for (auto &a : ch) {
                    auto keep = std::array<float, 64>{};
                    std::copy_n(a.dry, 64, keep.begin());
                    a = {};
                    std::copy_n(keep.begin(), 64, a.dry);
                }
                if (!hold) {
                    ref = wet = 0;
                    correction = goal = 1;
                }
            }
            sleeping = !on;
            if (on) {
                const Model model = modelFor(d, m, cal);
                const float matchDepth = std::min(1.f, d * 10);
                switch (q) {
                case 0:
                    apply<0>(data, i, channels, model, frame, ag, matchDepth, blend, g);
                    break;
                case 1:
                    apply<1>(data, i, channels, model, frame, ag, matchDepth, blend, g);
                    break;
                case 2:
                    apply<2>(data, i, channels, model, frame, ag, matchDepth, blend, g);
                    break;
                case 3:
                    apply<3>(data, i, channels, model, frame, ag, matchDepth, blend, g);
                    break;
                }
            } else
                for (int c = 0; c < channels; c++)
                    data[c][i] = frame.input[c] * g;
            sink(frame);
            pos = (pos + 1) & 63;
        }
    }
};
} // namespace ba
