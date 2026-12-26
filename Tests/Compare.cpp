// Compare the production core with 0.1.0 built by the SAME compiler in one process.
// Generate Legacy.h from the pinned commit as shown in installer.yml. Run without
// fast-math. CPU timings are informative, never a reason to fail on a shared runner.
#include "Legacy.h"
#include "../Source/Tape.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <vector>

namespace {
using Audio = std::array<std::vector<float>, 2>;
constexpr int block = 128, rate = 48000, repetitions = 8;
static_assert(previous::latency == ba::latency && ba::latency == 40);

void require(bool ok, const char *what) {
    if (!ok) {
        std::fprintf(stderr, "BA Tape comparison failed: %s\n", what);
        std::exit(1);
    }
}

// Deterministic broadband input, offset channels, loud transients and varying levels.
// Even the input generation, buffer copies and result comparisons are outside the timer.
Audio input(int hz) {
    Audio x;
    unsigned seed = 231381u;
    for (int c = 0; c < 2; ++c) {
        x[c].resize(3 * hz);
        for (int i = 0; i < 3 * hz; ++i) {
            seed = seed * 1664525u + 1013904223u;
            const double phase = 6.283185307179586 * i / hz;
            const double noise = (int(seed >> 16) - 32768) / 32768.0;
            const double signal = .21 * std::sin((97 + 13 * c) * phase) +
                                  .13 * std::sin((705 + 44 * c) * phase) + .075 * noise;
            x[c][i] = float((.72 + .53 * std::sin(3 * phase)) * signal +
                            (i % (hz / 8) == c ? 1.5 : 0.0));
        }
    }
    return x;
}

struct Null {
    double energy = 0, error = 0, peak = 0;
    long changed = 0, samples = 0;

    void add(float before, float after) {
        require(std::isfinite(before) && std::isfinite(after), "non-finite samples");
        const double delta = double(after) - before;
        energy += double(before) * before;
        error += delta * delta;
        peak = std::max(peak, std::abs(delta));
        changed += std::memcmp(&before, &after, sizeof(float)) != 0;
        ++samples;
    }
    void report(bool exact) const {
        require(energy > 0 && samples > 0, "empty reference");
        const double relative = std::sqrt(error / energy);
        std::printf(",%ld,%ld,%.9g,%.9g\n", samples, changed, peak, relative);
        require((!exact || !changed) && peak < 1.e-4 && relative < 3.e-6, "audio mismatch");
    }
};

// Exclude time taken by other users of a hosted runner. No other threads are
// involved in the fallback for systems without POSIX thread CPU clocks.
double cpuSeconds() {
#ifdef CLOCK_THREAD_CPUTIME_ID
    timespec value{};
    require(clock_gettime(CLOCK_THREAD_CPUTIME_ID, &value) == 0, "thread CPU clock");
    return double(value.tv_sec) + 1.e-9 * double(value.tv_nsec);
#else
    return double(std::clock()) / CLOCKS_PER_SEC;
#endif
}

template <class Core>
double render(Core &tape, Audio &audio, int channels, int quality, float drive, float mode) {
    const double start = cpuSeconds();
    for (int i = 0; i < 3 * rate; i += block) {
        float *data[] = {audio[0].data() + i, audio[1].data() + i};
        tape.run(data, channels, block, {drive, mode, 1, 0, 1, quality}, [](auto) {});
    }
    // Percentage of time available to one core, one instance, three seconds of audio.
    return (cpuSeconds() - start) * (100. / 3.);
}

double median(std::array<double, repetitions> v) {
    std::sort(v.begin(), v.end());
    return .5 * (v[repetitions / 2 - 1] + v[repetitions / 2]);
}

void steady(const Audio &source, int channels, int quality, float drive, float mode) {
    previous::Tape before;
    ba::Tape after;
    before.prepare(rate);
    after.prepare(rate);
    std::array<double, repetitions> oldTimes{}, newTimes{};
    Audio old = source, now = source;
    // Untimed for reporting purposes. Calibration and all ramps settle first.
    render(before, old, channels, quality, drive, mode);
    render(after, now, channels, quality, drive, mode);
    require(after.learned.load() > 0 && before.learned.load() == after.learned.load(), "calibration");
    Null diff;
    for (int run = 0; run < repetitions; ++run) {
        old = source;
        now = source;
        auto original = [&] { oldTimes[run] = render(before, old, channels, quality, drive, mode); };
        auto candidate = [&] { newTimes[run] = render(after, now, channels, quality, drive, mode); };
        // Balanced AB/BA pairs limit bias from frequency scaling and cache temperature.
        if (run % 2) {
            candidate();
            original();
        } else {
            original();
            candidate();
        }
        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < 3 * rate; ++i)
                diff.add(old[c][i], now[c][i]);
    }
    const double a = median(oldTimes), b = median(newTimes);
    std::printf("%s,%d,%d,%d,%.6f,%.6f,%.2f", !drive ? "dry" : mode ? "master" : "track",
                rate, channels, 1 << quality, a, b, 100 * (1 - b / a));
    diff.report(!drive);
}

// Include the observer path, sample-rate dependent ramps, quality switches, silence,
// recalibration, a restored trim and abrupt control changes on odd block boundaries.
void automate(const Audio &source, int hz, int channels) {
    previous::Tape before;
    ba::Tape after;
    before.prepare(hz);
    after.prepare(hz);
    Audio a = source, b = source;
    constexpr int sizes[] = {1, 7, 32, 64, 127, 256, 512, 2048};
    previous::Frame frames[2048];
    Null output, residual;
    int i = 0, last = -1, step = 0;
    while (i < hz * 3) {
        const int n = std::min(sizes[step % 8], 3 * hz - i);
        const int stage = i * 10 / hz;
        if (stage != last && (stage == 13 || stage == 24)) {
            before.request = after.request = stage == 13 ? 0.f : 1.7f;
        }
        last = stage;
        const int q = (stage / 2) % 4;
        const float drive = stage % 8 == 0 ? 0.f : float((stage * 37) % 101) / 100.f;
        const float mix = stage % 7 == 5 ? 0.f : (stage % 3 ? 1.f : .33f);
        const float mode = float((stage / 3) % 2), gain = float(stage % 9 - 4), ag = float(stage % 2);
        float *old[] = {a[0].data() + i, a[1].data() + i};
        float *now[] = {b[0].data() + i, b[1].data() + i};
        if (stage == 17 || stage == 18)
            for (int c = 0; c < channels; ++c) {
                std::fill_n(old[c], n, 0.f);
                std::fill_n(now[c], n, 0.f);
            }
        int index = 0;
        before.run(old, channels, n, {drive, mode, mix, gain, ag, q},
                   [&](previous::Frame f) { frames[index++] = f; });
        require(index == n, "reference observer");
        index = 0;
        after.run(now, channels, n, {drive, mode, mix, gain, ag, q}, [&](ba::Frame f) {
            require(index < n, "extra observer frames");
            for (int c = 0; c < channels; ++c) {
                require(frames[index].input[c] == f.input[c], "observer delay");
                residual.add(frames[index].added[c], f.added[c]);
            }
            ++index;
        });
        require(index == n, "missing observer frames");
        require(before.learned.load() == after.learned.load(), "relearn or recalled calibration");
        for (int c = 0; c < channels; ++c)
            for (int j = 0; j < n; ++j)
                output.add(old[c][j], now[c][j]);
        i += n;
        ++step;
    }
    std::printf("automation,%d,%d,mixed,,,", hz, channels);
    output.report(false);
    std::printf("observer,%d,%d,mixed,,,", hz, channels);
    residual.report(false);
}
} // namespace

int main() {
    std::puts("case,sample_rate,channels,factor,old_percent_one_core,new_percent_one_core,"
              "cpu_reduction_percent,samples,changed_samples,max_abs_error,relative_rms_error");
    const Audio source = input(rate);
    for (int channels : {1, 2})
        for (int q = 0; q < 4; ++q) {
            steady(source, channels, q, 0, 0);
            steady(source, channels, q, .65f, 0);
            steady(source, channels, q, .65f, 1);
        }
    for (int hz : {44100, 48000, 88200, 96000, 176400, 192000}) {
        const auto signal = input(hz);
        for (int channels : {1, 2})
            automate(signal, hz, channels);
    }
}
