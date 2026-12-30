# BA Phase and BA Gang

Two mono and stereo Audio Units for Intel Macs on the independent `ba-align-build` branch. The BA Tape and BA Clip branches are separate. This is an early build for checking against real sessions.

**BA Phase 0.1.1 is awaiting a Mac build.** The new snare detector, diagnostics and manual polarity switch are in this branch. They passed local DSP and JUCE processor tests. GitHub could not assign a macOS runner. The previous installer below still contains BA Phase 0.1.0 and does not include these changes.

**[Original pair including BA Gang 0.1.0](https://github.com/52chick52/BA-Tape/releases/download/align-v0.1.0-pkg/BA-Align-Intel.pkg)** &nbsp; · &nbsp; [Illustrated Logic guide](BA-Align-Logic-Guide.pdf) &nbsp; · &nbsp; [Release and test reports](https://github.com/52chick52/BA-Tape/releases/tag/align-v0.1.0-pkg)

Quit Logic, open the package, then reopen Logic. Look under **Audio FX → Audio Units → BA**. The installer is unsigned and has not been notarized. Apple may warn or block it. Leave macOS security protections on. This package targets Intel Macs running macOS 12 or later.

## Snare top and sample in BA Phase 0.1.1

1. Insert BA Phase on the snare top and sample separately. If your overheads and other drum mics are already in group A, put the two snare tracks in B. Check for **2 linked tracks**. If the top mic is already aligned to the overheads, use a second instance on it for B.
2. Select **Make guide** on the top mic. Click **Learn group** or **Learn again** once on either track. Play a section with several clear shared hits and stop, or let it learn for 12 seconds. The sample should start within 20 ms of the top mic.
3. Replay in mono. **Original** and **Aligned** switch the group together. On the sample, **Flip polarity** or **Undo flip** reverses the sign while keeping the current offset. A new learning pass replaces that choice. Save the Logic project.

**Waveform matched** indicates consistent timing and polarity across the waveforms. **Drum body matched** means the plug-in paired the attacks and looked for the delay and polarity that help the body of the hits add together. It uses a band-limited copy only for analysis. The output signal gets a fixed delay and optional polarity reversal across the entire track. If the samples move around from hit to hit or have different tunings, no single setting can make them agree at every frequency.

- **Check input** or **Check guide** means the detector needs a clearer hit from that input. Check routing and mute status.
- **Hits differ** means it could not pair the attacks reliably. Check trigger timing, turn Cycle off and try a longer passage.
- **Phase varies** means there was no reliable fixed phase relationship. Compare polarity manually in mono.
- **No overlap** means there was too little shared playback. Start both tracks together.

## Start in Logic

Put one copy of the same plug-in **first on each individual recorded track**. Keep every copy in group A unless you want separate groups. The first one is the guide. Click **Make guide** on a different track to change this and clear the old alignment. Only instances of the same plug-in in the same host process and group can communicate. Check the linked count. Keep one project open while learning.

Click **Learn group** once, play from just before the passage, and stop at the end. Play the same passage again and compare **Original** and **Aligned**. This switches the whole group. No match means the track stays unchanged. No regions are edited. Save the Logic project to keep the correction data. Relearning replaces the previous map.

- **BA Phase** works on different mics that hear the same drum hits. Start with stereo overheads as the guide. Play up to 12 seconds with several hits from each drum. It looks for one consistent offset within 20 ms and a possible polarity flip per track. Stereo channels move together. Check in mono, especially with room mics. On a difficult kit try a separate group for snare top and bottom, or kick in and out.
- **BA Gang** is for several takes of the same chant. Choose the clearest performance. Leave a little space at both ends and play a continuous section up to three minutes. Try 85% Tightness. Reduce it to keep voices loose. It matches nearby attacks within 140 ms, makes short timing edits and crossfades between them. It does not tune singing or identify lyrics. Listen for doubled or clipped syllables on crowded phrases. The map follows the captured timeline. Learn again after moving or editing regions.

Mix with Logic plug-in latency compensation set to All. Use these on recorded tracks, outside Low Latency Mode. Lookahead is 25 ms for Phase and 160 ms for Gang, including Original, so that tracks can move earlier. Avoid live monitoring through them.

## BA Phase 0.1.1 local checks

The [snare regression](Tests/layers.cpp) uses a varying top mic and a fixed sample, each generated separately with a different pitch, decay and wire noise. It includes timing jitter, early and late offsets, zero offset, reversing either input and reversing both. The first build passed 12 of 48 cases. Version 0.1.1 passed all 48 across 44.1, 48, 96 and 192 kHz and left all eight unrelated controls alone. The [processor test](Tests/smoke.cpp) verifies that flipping the sample upstream and relearning toggles the polarity decision while preserving the corrected output. It also checks the local polarity switch and recall.

Additional local tests used isolated public-domain hits from [Virtuosity Drums](https://github.com/sfzinstruments/virtuosity_drums) and [Sonic Pi](https://github.com/sonic-pi-net/sonic-pi/blob/9b639d4e282561e42375a5529d0459a680eb97f5/etc/samples/README.md). The detector matched seven of eight sample choices against a sequence of four different mic strikes repeated twice with their original onset spacing. One electronic snare had no reliable match. These examples are not a general success rate. No user recordings were used. Logic Pro testing on the target Mac remains outstanding.

## What the 0.1.0 paired build verified

The [Intel workflow](https://github.com/52chick52/BA-Tape/actions/runs/52750217636) installed the package on macOS 26.7.3. Both components passed Apple AU validation. An AU host opened two instances of each product and found one guide and one follower. With no correction loaded, 500 blocks in each layout matched the latency-aligned input bit for bit at 48 kHz. The build checked project-state recall and offline rendering in the JUCE test harness. Hands-on Logic Pro testing with real performances is still needed.

| Playback DSP | One stereo instance | 24 mono instances |
| --- | ---: | ---: |
| BA Phase | 0.121% | 2.390% |
| BA Gang | 0.048% | 1.009% |

The figures are the CPU time as a percentage of one core for one second of audio on the Intel build machine at 48 kHz and 128 frames per block. This test excludes learning, the editor and the DAW. The drum test uses a fractional delay. The gang test changes timing within the second.

The processor tests recovered an inverted 147-sample mic offset. Across eight synthetic vocal attacks, mean timing error fell from 48.20 ms to 24.08 ms at half Tightness and 0.49 ms at full Tightness. These controlled examples do not predict the error on a particular recording. Different voices can still trigger false matches, especially with continuous singing and similar rhythms.

**Original pair installer SHA-256** `6f7dafde8b0d976326881dfe7d76a8371e267af63be42d383aeb95b994b6d326`

## Building and testing

The workflow pins JUCE 8.0.6 from its upstream release. See [JUCE licensing](https://juce.com/legal/juce-8-licence/). JUCE is fetched at build time. There is no online service or runtime dependency. The standalone DSP tests need CMake 3.22+ and C++17.

```sh
cmake -S . -B dsp -DPLUGIN=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build dsp --parallel 3
ctest --test-dir dsp -V
```

See [.github/workflows/align.yml](.github/workflows/align.yml) for the complete Intel AU build, host checks and package commands. The 0.1.1 workflow is configured to package only BA Phase, with an ad hoc signature. The additional Sequoia workflow runs separately and cannot publish a release.
