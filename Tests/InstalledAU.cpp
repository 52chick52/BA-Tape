// Exercise the registered component through the public AUv2 host API.
// clang++ -std=c++17 -O2 Tests/InstalledAU.cpp -framework AudioToolbox -framework CoreFoundation
#include <AudioToolbox/AudioToolbox.h>
#include <CoreFoundation/CoreFoundation.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <vector>

namespace {
constexpr double rate = 48000.0, tau = 6.283185307179586;
constexpr UInt32 maxFrames = 512;
constexpr auto global = kAudioUnitScope_Global;

void check(OSStatus result, const char *what) {
    if (result != noErr) {
        std::fprintf(stderr, "BA Clip AU test failed at %s (%d)\n", what, int(result));
        std::exit(1);
    }
}
void require(bool ok, const char *what) { check(ok ? noErr : -1, what); }

struct Signal {
    UInt32 channels;
    float audio[2][maxFrames];
};
OSStatus feed(void *user, AudioUnitRenderActionFlags *, const AudioTimeStamp *, UInt32,
              UInt32 n, AudioBufferList *io) {
    auto &source = *static_cast<Signal *>(user);
    if (!io || io->mNumberBuffers != source.channels || n > maxFrames)
        return kAudioUnitErr_InvalidParameter;
    for (UInt32 c = 0; c < source.channels; ++c) {
        auto &b = io->mBuffers[c];
        if (b.mData)
            std::memcpy(b.mData, source.audio[c], n * sizeof(float));
        else
            b.mData = source.audio[c];
        b.mDataByteSize = n * sizeof(float);
    }
    return noErr;
}

// Ask the AU to translate dB into its host parameter range, which may be normalized.
void lowerThreshold(AudioUnit au) {
    UInt32 bytes = 0;
    check(AudioUnitGetPropertyInfo(au, kAudioUnitProperty_ParameterList, global, 0, &bytes,
                                   nullptr), "parameter list size");
    std::vector<AudioUnitParameterID> ids(bytes / sizeof(AudioUnitParameterID));
    require(!ids.empty() && bytes == ids.size() * sizeof(ids[0]), "parameter count");
    check(AudioUnitGetProperty(au, kAudioUnitProperty_ParameterList, global, 0, ids.data(),
                               &bytes), "parameter IDs");
    for (auto id : ids) {
        AudioUnitParameterInfo info{};
        bytes = sizeof(info);
        check(AudioUnitGetProperty(au, kAudioUnitProperty_ParameterInfo, global, id, &info,
                                   &bytes), "parameter info");
        bool threshold = info.cfNameString && CFEqual(info.cfNameString, CFSTR("Threshold"));
        if (info.cfNameString && (info.flags & kAudioUnitParameterFlag_CFNameRelease))
            CFRelease(info.cfNameString);
        if (threshold) {
            AudioUnitParameterValueFromString db{};
            db.inParamID = id;
            db.inString = CFSTR("-12");
            bytes = sizeof(db);
            check(AudioUnitGetProperty(au, kAudioUnitProperty_ParameterValueFromString, global,
                                       0, &db, &bytes), "translate -12 dB threshold");
            require(db.outValue > info.minValue && db.outValue < info.maxValue,
                    "threshold in parameter range");
            check(AudioUnitSetParameter(au, id, global, 0, db.outValue, 0), "set Threshold");
            AudioUnitParameterValue actual = 0;
            check(AudioUnitGetParameter(au, id, global, 0, &actual), "get Threshold");
            require(std::abs(actual - db.outValue) < 1.e-4f, "threshold readback");
            return;
        }
    }
    require(false, "Threshold parameter missing");
}

float drySample(int i, UInt32 channel) {
    if (i < 0)
        return 0;
    // Distinct channels, with headroom for interpolation above the sample peaks.
    return (int((i * (37 + 12 * channel) + 39 * channel) % 509) - 254) / 2048.f;
}

void run(AudioComponent component, UInt32 channels) {
    AudioUnit au = nullptr;
    check(AudioComponentInstanceNew(component, &au), "instantiate AU");
    AudioStreamBasicDescription fmt{rate, kAudioFormatLinearPCM,
                                     kAudioFormatFlagsNativeFloatPacked |
                                         kAudioFormatFlagIsNonInterleaved,
                                     4, 1, 4, channels, 32, 0};
    for (auto scope : {kAudioUnitScope_Input, kAudioUnitScope_Output})
        check(AudioUnitSetProperty(au, kAudioUnitProperty_StreamFormat, scope, 0, &fmt,
                                   sizeof(fmt)), "set stream format");
    Signal in{channels, {}};
    AURenderCallbackStruct cb{feed, &in};
    check(AudioUnitSetProperty(au, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input,
                               0, &cb, sizeof(cb)), "install input callback");
    check(AudioUnitInitialize(au), "initialize AU");
    Float64 latency = -1;
    UInt32 bytes = sizeof(latency);
    check(AudioUnitGetProperty(au, kAudioUnitProperty_Latency, global, 0, &latency, &bytes),
          "reported latency");
    require(std::abs(latency * rate - 40) < 1.e-5, "expected 40 samples of latency");
    int delay = int(std::lround(latency * rate));
    AudioTimeStamp time{};
    time.mFlags = kAudioTimeStampSampleTimeValid;
    float out[2][maxFrames]{};
    struct {
        UInt32 count;
        AudioBuffer channel[2];
    } buffers{channels, {}};
    auto render = [&](UInt32 n) {
        for (UInt32 c = 0; c < channels; ++c)
            buffers.channel[c] = {1, UInt32(n * sizeof(float)), out[c]};
        AudioUnitRenderActionFlags flags = 0;
        check(AudioUnitRender(au, &flags, &time, 0, n,
                              reinterpret_cast<AudioBufferList *>(&buffers)), "render");
        time.mSampleTime += n;
        for (UInt32 c = 0; c < channels; ++c)
            require(buffers.channel[c].mData && buffers.channel[c].mDataByteSize >= n * sizeof(float),
                    "missing output samples");
    };
    int offset = 0;
    for (UInt32 n : {32u, 64u, 128u, 256u, 512u}) {
        for (int block = 0; block < 100; ++block) {
            for (UInt32 c = 0; c < channels; ++c)
                for (UInt32 i = 0; i < n; ++i)
                    in.audio[c][i] = drySample(offset + int(i), c);
            render(n);
            for (UInt32 c = 0; c < channels; ++c) {
                auto *data = static_cast<const float *>(buffers.channel[c].mData);
                for (UInt32 i = 0; i < n; ++i) {
                    float expected = drySample(offset + int(i) - delay, c);
                    require(std::memcmp(data + i, &expected, sizeof(float)) == 0,
                            "under-threshold latency-aligned bit comparison");
                }
            }
            offset += int(n);
        }
    }
    // Coherent 1 kHz sine, with enough settling time for parameter ramps.
    // Check level AND harmonic output so linear attenuation cannot pass.
    lowerThreshold(au);
    double real[2]{}, imag[2]{}, peak[2]{};
    for (int block = 0; block < 100; ++block) {
        for (UInt32 c = 0; c < channels; ++c)
            for (int i = 0; i < 480; ++i)
                in.audio[c][i] = float(.8 * std::sin(tau * (i + 12 * c) / 48.0));
        render(480);
        for (UInt32 c = 0; c < channels; ++c) {
            auto *data = static_cast<const float *>(buffers.channel[c].mData);
            for (int i = 0; i < 480; ++i) {
                require(std::isfinite(data[i]), "finite clipped output");
                if (block >= 90) {
                    peak[c] = std::max(peak[c], std::abs(double(data[i])));
                    real[c] += data[i] * std::cos(tau * i / 16.0);
                    imag[c] += data[i] * std::sin(tau * i / 16.0);
                }
            }
        }
    }
    std::printf("%u channels at 48 kHz, 500 bit-exact under-threshold blocks at %d samples latency\n",
                unsigned(channels), delay);
    for (UInt32 c = 0; c < channels; ++c) {
        const double h3 = 2 * std::hypot(real[c], imag[c]) / 4800;
        std::printf("Channel %u, 1 kHz input peak 0.8, threshold -12 dB, output peak %.2f dBFS, "
                    "third harmonic %.2f dBFS\n",
                    unsigned(c + 1), 20 * std::log10(peak[c]), 20 * std::log10(h3));
        // The guard is in sample space. A reconstructed waveform can peak higher.
        require(peak[c] > .247 && peak[c] < .25121, "expected peak reduction");
        require(h3 > .04 && h3 < .16, "expected third harmonic from hard clipping");
    }
    check(AudioUnitUninitialize(au), "uninitialize");
    check(AudioComponentInstanceDispose(au), "dispose");
}
} // namespace

int main() {
    AudioComponentDescription desc{'aufx', 'BaCl', 'BaAu', 0, 0};
    auto component = AudioComponentFindNext(nullptr, &desc);
    require(component != nullptr, "find aufx BaCl BaAu");
    run(component, 1);
    run(component, 2);
}
