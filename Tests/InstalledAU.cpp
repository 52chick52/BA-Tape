// Exercise the registered component through the public AUv2 host API.
// clang++ -std=c++17 -O2 Tests/InstalledAU.cpp -framework AudioToolbox -framework CoreFoundation
#include <AudioToolbox/AudioToolbox.h>
#include <CoreFoundation/CoreFoundation.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

namespace {
constexpr double rate = 48000.0;
constexpr UInt32 maxFrames = 512;
constexpr auto global = kAudioUnitScope_Global;

void check(OSStatus result, const char *what) {
    if (result != noErr) {
        std::fprintf(stderr, "BA Align AU test failed at %s (%d)\n", what, int(result));
        std::exit(1);
    }
}
void require(bool ok, const char *what) { check(ok ? noErr : -1, what); }

// Read the JUCE AUv2 state from the registered component without loading
// private plugin symbols. The v1 header has little-endian ID, group, guide.
struct Role {
    int group = -1;
    bool guide = false;
};
Role readRole(AudioUnit unit, UInt32 stateID) {
    CFPropertyListRef info = nullptr;
    UInt32 bytes = sizeof(info);
    auto status = AudioUnitGetProperty(unit, kAudioUnitProperty_ClassInfo, global, 0,
                                       &info, &bytes);
    if (status != noErr || !info) return {};
    Role role;
    if (CFGetTypeID(info) == CFDictionaryGetTypeID()) {
        auto value = CFDictionaryGetValue(static_cast<CFDictionaryRef>(info),
                                          CFSTR("jucePluginState"));
        if (value && CFGetTypeID(value) == CFDataGetTypeID()) {
            auto data = static_cast<CFDataRef>(value);
            if (CFDataGetLength(data) >= 9) {
                auto raw = CFDataGetBytePtr(data);
                auto word = [raw](int i) {
                    return UInt32(raw[i]) | (UInt32(raw[i+1]) << 8) |
                           (UInt32(raw[i+2]) << 16) | (UInt32(raw[i+3]) << 24);
                };
                if (word(0) == stateID && word(4) < 4 && raw[8] <= 1)
                    role = {int(word(4)), raw[8] != 0};
            }
        }
    }
    CFRelease(info);
    return role;
}

void checkPair(AudioComponent component, UInt32 stateID) {
    AudioUnit first = nullptr, second = nullptr;
    check(AudioComponentInstanceNew(component, &first), "open first linked instance");
    check(AudioComponentInstanceNew(component, &second), "open second linked instance");
    // JUCE attaches each processor on construction. Read both roles while
    // both are alive, before any preset or project state has been loaded.
    auto a = readRole(first, stateID), b = readRole(second, stateID);
    check(AudioComponentInstanceDispose(second), "dispose second linked instance");
    check(AudioComponentInstanceDispose(first), "dispose first linked instance");
    if (a.group < 0 || b.group < 0) {
        std::puts("AU pair diagnostic skipped. ClassInfo has no readable BA state.");
        return;
    }
    std::printf("AU pair in this host, groups %d and %d, guide flags %d and %d\n",
                a.group, b.group, int(a.guide), int(b.guide));
    require(a.group == 0 && b.group == 0 && a.guide && !b.guide,
            "expected one guide and one follower in the same default group");
}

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

float drySample(int i, UInt32 channel) {
    if (i < 0)
        return 0;
    // Non-repeating over these blocks, with distinct channels.
    return (int((UInt32(i) * (37 + 12 * channel) + 39 * channel) % 131071) - 65535) / 65536.f;
}

void run(AudioComponent component, UInt32 channels, int latencyFrames) {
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
    require(std::abs(latency * rate - latencyFrames) < 1.e-3, "expected fixed latency");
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
                            "latency-aligned bit comparison");
                }
            }
            offset += int(n);
        }
    }
    std::printf("%u channels at 48 kHz, 500 bit-exact blocks at %d samples latency\n",
                unsigned(channels), delay);
    check(AudioUnitUninitialize(au), "uninitialize");
    check(AudioComponentInstanceDispose(au), "dispose");
}
} // namespace

int main(int argc, char **argv) {
    bool phaseOnly = argc == 2 && std::strcmp(argv[1], "phase") == 0;
    require(argc == 1 || phaseOnly, "expected optional phase argument");
    struct Product { const char *name; OSType code; int latencyFrames; };
    for (auto p : {Product{"BA Phase", 'BaPh', 1200}, Product{"BA Gang", 'BaGn', 7680}}) {
        if (phaseOnly && p.code != 'BaPh') continue;
        std::printf("Testing registered %s with no alignment settings\n", p.name);
        AudioComponentDescription desc{'aufx', p.code, 'BaAu', 0, 0};
        auto component = AudioComponentFindNext(nullptr, &desc);
        require(component != nullptr, "find registered effect");
        checkPair(component, p.code == 'BaPh' ? 0x50485301u : 0x474e4701u);
        run(component, 1, p.latencyFrames);
        run(component, 2, p.latencyFrames);
    }
}
