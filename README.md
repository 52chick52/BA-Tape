# BA Phase and BA Gang

Two mono and stereo Audio Units for Intel Macs, built together on the independent `ba-align-build` branch. The BA Tape and BA Clip branches are separate. This is an early build for checking against real sessions.

## Start in Logic

Put one copy of the same plug-in **first on each individual recorded track**. Keep every copy in group A unless you want separate groups. The first one is the guide. Click **Make guide** on a different track to change this and clear the old alignment. Only instances of the same plug-in in the same host process and group can communicate. Check the linked count. Keep one project open while learning.

Click **Learn group** once, play from just before the passage, and stop at the end. Play the same passage again and compare **Original** and **Aligned**. This switches the whole group. No match means the track stays unchanged. No regions are edited. Save the Logic project to keep the correction data. Relearning replaces the previous map.

- **BA Phase** works on different mics that hear the same drum hits. Start with stereo overheads as the guide. Play up to 12 seconds with several hits from each drum. It looks for one consistent offset within 20 ms and a possible polarity flip per track. Stereo channels move together. Check in mono, especially with room mics. On a difficult kit try a separate group for snare top and bottom, or kick in and out.
- **BA Gang** is for several takes of the same chant. Choose the clearest performance. Leave a little space at both ends and play a continuous section up to three minutes. Try 85% Tightness. Reduce it to keep voices loose. It matches nearby attacks within 140 ms, makes short timing edits and crossfades between them. It does not tune singing or identify lyrics. Listen for doubled or clipped syllables on crowded phrases. The map follows the captured timeline. Learn again after moving or editing regions.

Mix with Logic plug-in latency compensation set to All. Use these on recorded tracks, outside Low Latency Mode. Lookahead is 25 ms for Phase and 160 ms for Gang, including Original, so that tracks can move earlier. Avoid live monitoring through them.

## Building and testing

The workflow pins JUCE 8.0.6 from its upstream release. See [JUCE licensing](https://juce.com/legal/juce-8-licence/). JUCE is fetched at build time. There is no online service or runtime dependency. The standalone DSP tests need CMake 3.22+ and C++17.

```sh
cmake -S . -B dsp -DPLUGIN=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build dsp --parallel 3
ctest --test-dir dsp -V
```

See [.github/workflows/align.yml](.github/workflows/align.yml) for the complete Intel AU build, host checks and package commands. The package contains only the two components. Components use ad hoc signatures. The installer is unsigned and unnotarized. Keep macOS protections enabled.
