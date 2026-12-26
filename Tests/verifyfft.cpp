#include "../Source/Plugin.cpp"
#include <iostream>
#include <complex>
using namespace juce;
constexpr int fftN = 4096;
constexpr double tau = 6.283185307179586;
using samples = std::array<float, fftN>;
double value(const samples &x, int k) {
    std::complex<double> c;
    for (int j = 0; j < fftN; j++) {
        double window = 1 - std::cos(tau * j / (fftN - 1));
        c += window * x[j] *
             std::complex<double>(std::cos(tau * k * j / fftN), std::sin(tau * k * j / fftN));
    }
    return 2 * std::abs(c) / (fftN - 1);
}
int main() {
    ScopedJuceInitialiser_GUI gui;
    std::cout << "rate,Hz,quality,mode,mix,output,input_fft,input_expected,residual_third_fft,residual_"
                 "third_expected,meter\n";
    for (int rate : {32000, 40000, 44100, 48000, 88200, 96000, 176400, 192000}) {
        Processor p;
        p.prepareToPlay(rate, 128);
        MidiBuffer m;
        std::unique_ptr<Panel> panel(static_cast<Panel *>(p.createEditor()));
        for (int freq : {100, 1000, 5000})
            for (int quality = 0; quality < 4; quality++)
                for (int mode = 0; mode < 2; mode++) {
                    p.reset();
                    p.tape.request.store(.871f);
                    float mix = mode ? .63f : .78f, output = mode ? 3.f : -4.f;
                    const float params[] = {82.f, float(mode), mix * 100.f, output, 0.f, float(quality)};
                    for (int j = 0; j < 6; j++) {
                        auto *param = p.state.getParameter(ids[j]);
                        param->setValueNotifyingHost(param->convertTo0to1(params[j]));
                    }
                    AudioBuffer<float> b(2, 128);
                    samples input, residual;
                    for (int block = 0; block < 64; block++) {
                        for (int index = 0; index < 128; ++index) {
                            int t = block * 128 + index;
                            float x = .2f * std::sin(tau * freq * t / rate);
                            b.setSample(0, index, x);
                            b.setSample(1, index, -x);
                        }
                        p.processBlock(b, m);
                        if (block < 32)
                            continue;
                        for (int index = 0; index < 128; ++index) {
                            int t = block * 128 + index;
                            float x = .2f * std::sin(tau * freq * (t - 40) / rate);
                            input[t % fftN] = x;
                            residual[t % fftN] =
                                b.getSample(0, index) - x * std::pow(10.f, output / 20.f);
                        }
                    }
                    for (auto &s : panel->bins)
                        std::fill_n(s, fftN / 2 + 1, 0);
                    panel->timerCallback();
                    int k = std::lround(freq * double(fftN) / rate);
                    int k3 = std::lround(3 * freq * double(fftN) / rate);
                    double a = panel->bins[0][k], b3 = panel->bins[1][k3];
                    double expectedA = value(input, k), expectedB = value(residual, k3);
                    std::cout << rate << "," << freq << "," << (1 << quality) << "," << mode << ","
                              << mix << "," << output << "," << a << "," << expectedA << "," << b3 << ","
                              << expectedB << "," << panel->meter << "\n";
                    if (!(std::abs(a - expectedA) < .00001 && std::abs(b3 - expectedB) < .00001 &&
                          panel->meter > 0))
                        return 1;
                }
        auto image = panel->createComponentSnapshot(panel->getLocalBounds());
        if (!image.isValid())
            return 2;
    }
}
