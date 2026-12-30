# BA Phase and BA Gang

Two mono and stereo Audio Units for Intel Macs, built together on the independent `ba-align-build` branch. The BA Tape and BA Clip branches are separate. This is an early build for checking against real sessions.

**[Download both Audio Units for Intel Mac](https://github.com/52chick52/BA-Tape/releases/download/align-v0.1.0-pkg/BA-Align-Intel.pkg)** &nbsp; · &nbsp; [Illustrated Logic guide](BA-Align-Logic-Guide.pdf) &nbsp; · &nbsp; [Release and test reports](https://github.com/52chick52/BA-Tape/releases/tag/align-v0.1.0-pkg)

Quit Logic, open the package, then reopen Logic. Look under **Audio FX → Audio Units → BA**. The installer is unsigned and has not been notarized. Apple may warn or block it. Leave macOS security protections on. This package targets Intel Macs running macOS 12 or later.

## Start in Logic

Put one copy of the same plug-in **first on each individual recorded track**. Keep every copy in group A unless you want separate groups. The first one is the guide. Click **Make guide** on a different track to change this and clear the old alignment. Only instances of the same plug-in in the same host process and group can communicate. Check the linked count. Keep one project open while learning.

Click **Learn group** once, play from just before the passage, and stop at the end. Play the same passage again and compare **Original** and **Aligned**. This switches the whole group. No match means the track stays unchanged. No regions are edited. Save the Logic project to keep the correction data. Relearning replaces the previous map.

- **BA Phase** works on different mics that hear the same drum hits. Start with stereo overheads as the guide. Play up to 12 seconds with several hits from each drum. It looks for one consistent offset within 20 ms and a possible polarity flip per track. Stereo channels move together. Check in mono, especially with room mics. On a difficult kit try a separate group for snare top and bottom, or kick in and out.
- **BA Gang** is for several takes of the same chant. Choose the clearest performance. Leave a little space at both ends and play a continuous section up to three minutes. Try 85% Tightness. Reduce it to keep voices loose. It matches nearby attacks within 140 ms, makes short timing edits and crossfades between them. It does not tune singing or identify lyrics. Listen for doubled or clipped syllables on crowded phrases. The map follows the captured timeline. Learn again after moving or editing regions.

Mix with Logic plug-in latency compensation set to All. Use these on recorded tracks, outside Low Latency Mode. Lookahead is 25 ms for Phase and 160 ms for Gang, including Original, so that tracks can move earlier. Avoid live monitoring through them.

## What the first build verified

The [Intel workflow](https://github.com/52chick52/BA-Tape/actions/runs/52750217636) installed the package on macOS 26.7.3. Both components passed Apple AU validation. An AU host opened two instances of each product and found one guide and one follower. With no correction loaded, 500 blocks in each layout matched the latency-aligned input bit for bit at 48 kHz. The build checked project-state recall and offline rendering in the JUCE test harness. Hands-on Logic Pro testing with real performances is still needed.

| Playback DSP | One stereo instance | 24 mono instances |
| --- | ---: | ---: |
| BA Phase | 0.121% | 2.390% |
| BA Gang | 0.048% | 1.009% |

The figures are the CPU time as a percentage of one core for one second of audio on the Intel build machine at 48 kHz and 128 frames per block. This test excludes learning, the editor and the DAW. The drum test uses a fractional delay. The gang test changes timing within the second.

The processor tests recovered an inverted 147-sample mic offset. Across eight synthetic vocal attacks, mean timing error fell from 48.20 ms to 24.08 ms at half Tightness and 0.49 ms at full Tightness. These controlled examples do not predict the error on a particular recording. Different voices can still trigger false matches, especially with continuous singing and similar rhythms.

**Installer SHA-256** `6f7dafde8b0d976326881dfe7d76a8371e267af63be42d383aeb95b994b6d326`

## Building and testing

The workflow pins JUCE 8.0.6 from its upstream release. See [JUCE licensing](https://juce.com/legal/juce-8-licence/). JUCE is fetched at build time. There is no online service or runtime dependency. The standalone DSP tests need CMake 3.22+ and C++17.

```sh
cmake -S . -B dsp -DPLUGIN=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build dsp --parallel 3
ctest --test-dir dsp -V
```

See [.github/workflows/align.yml](.github/workflows/align.yml) for the complete Intel AU build, host checks and package commands. The package contains only the two components, each with an ad hoc signature. The additional Sequoia workflow runs separately and cannot publish a release.
