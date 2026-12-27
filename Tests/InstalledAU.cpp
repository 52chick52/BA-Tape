// Exercise the registered component through the public AUv2 host API.
// clang++ -std=c++17 -O2 Tests/InstalledAU.cpp -framework AudioToolbox -framework CoreFoundation
#include <AudioToolbox/AudioToolbox.h>
#include <CoreFoundation/CoreFoundation.h>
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
        std::fprintf(stderr, "BA Tape II AU test failed at %s (%d)\n", what, int(result));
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

// The AU parameter IDs are opaque. Discover the Drive ID and AU-scaled maximum.
void turnUpDrive(AudioUnit au) {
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
        bool drive = info.cfNameString && CFEqual(info.cfNameString, CFSTR("Drive"));
        if (info.cfNameString && (info.flags & kAudioUnitParameterFlag_CFNameRelease))
            CFRelease(info.cfNameString);
        if (drive) {
            check(AudioUnitSetParameter(au, id, global, 0, info.maxValue, 0), "set Drive");
            return;
        }
    }
    require(false, "Drive parameter missing");
}

float drySample(int i, UInt32 channel) {
    if (i < 0)
        return 0;
    // Exactly representable samples including peaks above 0 dBFS.
    return (int((i * (37 + 12 * channel) + 39 * channel) % 509) - 254) / 128.f;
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
                            "Drive zero latency-aligned bit comparison");
                }
            }
            offset += int(n);
        }
    }
    // A coherent 1 kHz tone. Ignore the ramp and allow gain compensation to settle.
    turnUpDrive(au);
    double real = 0, imag = 0;
    for (int block = 0; block < 200; ++block) {
        for (UInt32 c = 0; c < channels; ++c)
            for (int i = 0; i < 480; ++i)
                in.audio[c][i] = float(.35 * std::sin(tau * i / 48.0));
        render(480);
        for (UInt32 c = 0; c < channels; ++c) {
            auto *data = static_cast<const float *>(buffers.channel[c].mData);
            for (int i = 0; i < 480; ++i) {
                require(std::isfinite(data[i]), "finite driven output");
                if (block >= 190 && c == 0) {
                    real += data[i] * std::cos(tau * i / 16.0);
                    imag += data[i] * std::sin(tau * i / 16.0);
                }
            }
        }
    }
    const double h3 = 2 * std::hypot(real, imag) / 4800;
    require(h3 > 1.e-4, "expected 3 kHz third harmonic from 1 kHz tone");
    check(AudioUnitUninitialize(au), "uninitialize");
    check(AudioComponentInstanceDispose(au), "dispose");
    std::printf("%u channels at 48 kHz, 500 bit-exact dry blocks at %d samples latency, "
                "driven third harmonic %.2f dBFS\n", unsigned(channels), delay, 20 * std::log10(h3));
}
} // namespace

int main() {
    AudioComponentDescription desc{'aufx', 'BaT2', 'BaAu', 0, 0};
    auto component = AudioComponentFindNext(nullptr, &desc);
    require(component != nullptr, "find aufx BaT2 BaAu");
    run(component, 1);
    run(component, 2);
}
