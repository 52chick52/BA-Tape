#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace ba {
constexpr int latency = 40;
constexpr int half = latency / 2;
constexpr int taps = 2 * half + 1;
constexpr int phases = 4;
struct Controls {
    float threshold = 0, softness = 0, output = 0;
};
struct Peaks {
    float input = 0, output = 0;
};
inline float gain(float db) { return std::pow(10.f, .05f * db); }

// Soft mode joins unity slope to the flat top with a C1 quadratic.
// The join spans 0.75 to 1.25 times the ceiling. Mid-ramp blends two shapes.
inline float transfer(float magnitude, float limit, float soft) {
    float hard = std::min(magnitude, limit);
    float bend = std::max(0.f, .25f * limit - std::abs(magnitude - limit));
    return hard - soft * bend * bend / limit;
}

struct Ramp {
    float now = 0, goal = 0, step = 0;
    int remaining = 0;
    void set(float v, int n) {
        if (!n) { now = goal = v; remaining = 0; }
        else if (v != goal) { goal = v; step = (goal - now) / n; remaining = n; }
    }
    float next() {
        if (remaining && !--remaining) now = goal;
        else if (remaining) now += step;
        return now;
    }
};

// Four polyphase lanes at each base sample. The dry signal only sees an
// integer delay. Filtering applies to the nonlinear difference exclusively.
struct alignas(16) Lanes { float p[phases]{}; };
struct Filters {
    Lanes up[taps]{}, down[taps]{};
    static double fir(double t, double cutoff) {
        constexpr double pi = 3.14159265358979323846;
        if (std::abs(t) >= half) return 0.;
        auto a = t * pi;
        double window = .42 + .5 * std::cos(a / half) + .08 * std::cos(2 * a / half);
        return window * (t == 0 ? cutoff : std::sin(cutoff * a) / a);
    }
    void prepare() {
        for (int p = 0; p < phases; ++p) {
            double a = 0, b = 0;
            double shift = double(p) / phases;
            for (int i = 0; i < taps; ++i) {
                a += up[i].p[p] = p ? float(fir(i - half + shift, 1)) : float(i == half);
                b += down[i].p[p] = float(fir(i - half - shift, .936));
            }
            for (int i = 0; i < taps; ++i) {
                up[i].p[p] /= float(a);
                down[i].p[p] /= float(phases * b);
            }
        }
    }
};

// Sum independent taps in parallel to shorten the accumulation chain.
template<bool synthesis> inline Lanes convolve(const Lanes* kernel, const float* src, const Lanes* delta) {
    Lanes v[4]{};
    for(int k = 0; k < taps - 1; k+=4) {
        for(int r=0; r<4; ++r)
            for(int p=0;p<phases;++p) {
                const auto y = synthesis ? delta[k+r].p[p] : src[k+r];
                v[r].p[p] += kernel[k+r].p[p] * y;
            }
    }
    Lanes result;
    for (int p=0;p<phases;++p) {
        const auto last = synthesis ? delta[taps-1].p[p] : src[taps-1];
        result.p[p] = (v[0].p[p]+v[1].p[p])+(v[2].p[p]+v[3].p[p])+kernel[taps-1].p[p]*last;
    }
    return result;
}

struct Channel {
    float input[taps*2]{}, peaks[taps]{};
    Lanes residual[taps*2]{};
    int tail = 0;
    template<bool Meter>
    float one(float x, int j, const Filters& f, float limit, float shape, float trim, bool bypass, Peaks& reading) {
        input[j] = input[j + taps] = x;
        auto* source = input + j;
        auto u = convolve<false>(f.up,source,nullptr);
        float mx = std::max(std::max(std::abs(u.p[0]),std::abs(u.p[1])),
                            std::max(std::abs(u.p[2]),std::abs(u.p[3])));
        if constexpr (Meter) {
            peaks[j] = mx;
            reading.input = std::max(reading.input, peaks[(j+half)%taps]);
        }
        Lanes diff;
        if (mx > (shape == 0.f ? limit : limit * .75f)) {
            for (int p = 0; p < phases; ++p) {
                auto v = u.p[p];
                auto y = shape == 0 ? std::min(std::abs(v),limit) : transfer(std::abs(v),limit,shape);
                diff.p[p] = std::copysign(y,v) - v;
            }
            tail = taps;
        }
        residual[j] = residual[j+taps] = diff;
        float y = source[latency];
        if (tail > 0) {
            if (!bypass) {
                auto correction = convolve<true>(f.down,nullptr,residual+j);
                y += (correction.p[0] + correction.p[1]) + (correction.p[2] + correction.p[3]);
            }
            --tail;
        }
        if (!bypass) y = std::clamp(y,-limit,limit) * trim;
        if constexpr (Meter) reading.output = std::max(reading.output, std::abs(y));
        return y;
    }
};

class Clip {
    Filters filters;
    Channel channels[2]{};
    Ramp threshold, softness, output;
    int index = 0, slew = 0;
    bool first = true;
public:
    void prepare(double rate) {
        filters.prepare();
        slew = std::max(1, int(rate * .008));
        reset();
    }
    void reset() {
        for (auto& c : channels) c = {};
        first = true; index = 0;
    }
    template<bool Meter, typename Sink>
    void run(float* const* data, int count, int frames, Controls controls, bool bypass, Sink sink) {
        if (frames <= 0 || count <= 0) return;
        auto n = first ? 0 : slew;
        threshold.set(gain(controls.threshold),n);
        output.set(gain(controls.output),n);
        softness.set(controls.softness,n);
        first = false;
        for (int i = 0; i < frames; ++i) {
            float t = threshold.next(), s = softness.next(), g = output.next();
            Peaks meter;
            for (int ch = 0; ch < count; ++ch)
                data[ch][i] = channels[ch].one<Meter>(data[ch][i], index, filters, t, s, g, bypass, meter);
            if constexpr (Meter) sink(meter);
            if (--index < 0) index = taps-1;
        }
    }
};
}
