#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <atomic>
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
    int factor = 1, n = 1;
    float h[8][41]{}, decimate[8][41]{};
    void init(int q) {
        factor = 1 << q;
        int r = 8 + 4 * q;
        n = 2 * r + 1;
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
    float field, hf, lf, memory, knee, depth, relax;
};
struct Channel {
    float dry[64]{}, low = 0, mid = 0, mag = 0, prev = 0, root = 1, last = 0, soft = 1;
    float record[128]{}, delta[8][128]{}, pad[64]{};
    float lfState = 0, playback = 0, preDry = 0, preWet = 0;
    static float dot(const float *a, const float *b, int n) {
        float s0 = 0, s1 = 0, s2 = 0, s3 = 0;
        for (int i = 0; i < n - 1; i += 4) {
            s0 += a[i] * b[0];
            s1 += a[i + 1] * b[1];
            s2 += a[i + 2] * b[2];
            s3 += a[i + 3] * b[3];
            b += 4;
        }
        return (s0 + s1) + (s2 + s3) + a[n - 1] * b[0];
    }
    float process(float x, int pos, const Kernel &f, const Model &m, float bass, float treble) {
        low += bass * (x - low);
        mid += treble * (x - mid);
        float u = x + m.hf * (x - mid) + m.lf * low;
        int j = 63 - pos;
        record[j] = record[j + 64] = u;
        float y = 0;
        for (int p = 0; p < f.factor; p++) {
            float a = f.factor == 1 ? u : dot(f.h[p], record + j, f.n);
            // Relaxing remanence in the effective field. Subtract the
            // unit-slope branch before decimation to keep dry phase exact.
            float magBefore = mag;
            float z = a * m.field * (1 + m.memory * mag * mag);
            float r = std::sqrt(1 + z * z);
            float s = z / r;
            mag += m.relax * (s - mag);
            // Rationalised first antiderivative differences for both knees.
            float r2 = std::sqrt(1 + .25f * z * z);
            float d = (z + prev) * ((1 - m.knee) / (r + root) + m.knee / (r2 + soft) - .5f);
            root = r;
            prev = z;
            soft = r2;
            if (f.factor == 1) {
                float current = d;
                d = .5f * (d + last);
                last = current;
            }
            float residual = d * m.depth / (m.field * (1 + m.memory * magBefore * magBefore));
            if (f.factor == 1)
                y = residual;
            else {
                delta[p][j] = delta[p][j + 64] = residual;
                y += dot(f.decimate[p], delta[p] + j, f.n);
            }
        }
        float shelf = m.hf * (1 - treble);
        float decoded =
            (y / f.factor + shelf * playback - m.lf * (1 - bass) * lfState) / (1 + shelf + m.lf * bass);
        lfState += bass * (decoded - lfState);
        playback += treble * (decoded - playback);
        pad[pos] = decoded;
        return pad[(pos + 64 - latency + (f.factor == 1 ? 1 : f.n - 1)) & 63];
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
    float bass = 0, treble = 0, weight = 0, relax[4]{}, smooth = 0, correction = 1, goal = 1;
    bool first = true, sleeping = true;
    void learn(float power) {
        sum += power;
        if (++count < window)
            return;
        if (sum > window * 1.e-6) {
            energy += sum;
            if (++active >= 75) {
                float g = std::clamp(.12589254f / std::sqrt(float(energy / (active * window))), .0630957f,
                                     15.84893f);
                learned.store(g);
                trim.set(g, slew * 16);
            }
        }
        sum = 0;
        count = 0;
    }

  public:
    std::atomic<float> learned{0}, request{-1};
    void prepare(double rate) {
        slew = int(rate * .02);
        window = int(rate * .01);
        auto pole = [rate](double hz) { return float(1 - exp(-6.28318530718 * hz / rate)); };
        bass = pole(145);
        treble = pole(3200);
        weight = pole(1500);
        smooth = float(1 - exp(-1 / (rate * .45)));
        for (int i = 0; i < 4; i++) {
            bank[i].init(i);
            relax[i] = pole(760.0 / (1 << i));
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
        float recall = request.exchange(-1);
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
        out.set(std::pow(10.f, t.output * .05f), n);
        automatic.set(t.automatic, n);
        fade.set(q == t.quality ? 1 : 0, slew);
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
                float intensity = d * d;
                Model model{cal * (.55f + d * (2.5f - 1.4f * m) + intensity * (16 - 13 * m)),
                            d * (.52f - .35f * m),
                            d * (.22f - .32f * m),
                            d * (.17f - .105f * m),
                            .08f + .68f * m,
                            d * (1.65f - .65f * d) * (1 - .45f * m),
                            relax[q]};
                float a = 0, b = 0;
                for (int c = 0; c < channels; c++) {
                    auto &v = ch[c];
                    float x = frame.input[c], r = v.process(data[c][i], pos, bank[q], model, bass, treble);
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
                float match = 1 + ag * (correction - 1) * std::min(1.f, d * 10);
                for (int c = 0; c < channels; c++) {
                    float x = frame.input[c];
                    // Reference is x through identical gain and linear bypass.
                    frame.added[c] *= blend * match;
                    data[c][i] = g * (x * (1 + blend * (match - 1)) + frame.added[c]);
                    frame.added[c] *= g;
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
