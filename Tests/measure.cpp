#include "../Source/Tape.h"
#include <vector>
#include <iostream>
#include <chrono>
#include <random>
#include <cstdio>
#include <cstdlib>
using namespace ba;
using V = std::vector<float>;
constexpr double tau = 6.283185307179586;
void check(bool b) {
    if (!b) {
        std::cerr << "DSP check failed\n";
        std::exit(1);
    }
}
auto discard = [](Frame) {};
int main(int argc, char **argv) {
    if (argc > 1) {
        if (argc != 7 || std::atoi(argv[1]) < 0 || std::atoi(argv[1]) > 3)
            return 2;
        int q = atoi(argv[1]), m = atoi(argv[2]), rate = atoi(argv[3]);
        float d = atof(argv[4]), mix = atof(argv[5]), ag = atof(argv[6]);
        V v(127);
        Tape t;
        t.prepare(rate);
        while (auto n = fread(v.data(), 4, v.size(), stdin)) {
            auto p = v.data();
            t.run(&p, 1, int(n), {d, float(m), mix, 0, ag, q}, discard);
            fwrite(p, 4, n, stdout);
        }
        return 0;
    }
    std::mt19937 rng(73);
    for (int rate : {44100, 48000, 88200, 96000, 176400, 192000})
        for (int c : {1, 2})
            for (int q = 0; q < 4; q++)
                for (int block : {1, 32, 127, 1024}) {
                    Tape t;
                    t.prepare(rate);
                    float a[2][1024], prev[2][64]{};
                    float *p[] = {a[0], a[1]};
                    int pos = 0;
                    for (int j = 0; j < 12; j++) {
                        for (auto &row : a)
                            for (auto &x : row)
                                x = j == 0 ? 0 : std::uniform_real_distribution<float>(-8, 8)(rng);
                        float copy[2][1024];
                        std::copy_n(a[0], 1024, copy[0]);
                        std::copy_n(a[1], 1024, copy[1]);
                        Params par{j < 3 ? 0.f : 1.f, float(j % 2), j < 3 ? 1.f : 0.f, 0, 1, q};
                        if (j >= 6) {
                            par.mix = 1;
                            par.quality = j % 4;
                        }
                        if (j == 3)
                            t.reset(), pos = 0;
                        if (j == 3)
                            for (auto &row : prev)
                                std::fill_n(row, 64, 0);
                        t.run(p, c, block, par, discard);
                        for (int i = 0; i < block; i++, pos++)
                            for (int k = 0; k < c; k++) {
                                check(std::isfinite(a[k][i]));
                                if (j < 6)
                                    check(a[k][i] == prev[k][(pos + 64 - latency) % 64]);
                                prev[k][pos % 64] = copy[k][i];
                            }
                    }
                }
    // Sweep parameters while changing filter banks. Settle at zero
    // and verify the delay line survives every transition.
    for (int rate : {44100, 96000, 192000}) {
        Tape t;
        t.prepare(rate);
        float data[66], ring[64]{};
        auto ptr = data;
        for (int j = 0; j < 2400; j++) {
            for (int i = 0; i < 66; i++)
                data[i] = 3 * std::sin(float(.035 * (66 * j + i)));
            auto dry = std::array<float, 66>{};
            std::copy_n(data, 66, dry.begin());
            float d = j > 2100 ? 0.f : float((j * 29) % 101) * .01f;
            t.run(&ptr, 1, 66, {d, float((j / 99) % 2), 1, 0, 1, (j / 191) % 4},
                  [](Frame f) { check(std::isfinite(f.added[0])); });
            for (int i = 0; i < 66; i++) {
                int n = 66 * j + i;
                if (j > 2200)
                    check(data[i] == ring[(n + 64 - latency) & 63]);
                check(std::isfinite(data[i]));
                ring[n & 63] = dry[i];
            }
        }
    }
    std::cout << "quality,instances,channels,percent_one_core\n";
    for (int q = 0; q < 4; q++)
        for (int instances : {1, 10, 24, 40}) {
            int c = instances == 1 ? 2 : 1;
            std::vector<Tape> t(instances);
            for (auto &a : t)
                a.prepare(48000);
            float x[2][128], s[128];
            float *p[] = {x[0], x[1]};
            for (int i = 0; i < 128; i++)
                s[i] = .2f * sin(tau * 3 * i / 128);
            auto start = std::chrono::steady_clock::now();
            double result = 0;
            for (int b = 0; b < 375; b++)
                for (auto &a : t) {
                    for (int k = 0; k < c; k++)
                        std::copy_n(s, 128, p[k]);
                    a.run(p, c, 128, {.65f, 0, 1, 0, 1, q}, discard);
                    result += x[0][b % 128];
                }
            check(std::isfinite(result));
            std::cout << (1 << q) << "," << instances << "," << c << ","
                      << std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() * 100
                      << "\n";
        }
}
