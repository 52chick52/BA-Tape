# BA Tape · 0.1 development preview

![The JUCE editor processing a stereo sine through Vocal Density](BA-Tape.png)

This is a source release. The processor and editor have been exercised on x86-64 Linux. The macOS AU target still needs an Apple build, validation and listening tests. There is no signed, notarized installer in this archive.

## Build and install on your Mac

1. Quit Logic. Install Apple's Xcode Command Line Tools by running `xcode-select --install` in Terminal if needed. Install [CMake](https://cmake.org/download/) in Applications. Use version 3.22 or newer.
2. Unzip the folder. Open Terminal, type `cd ` including the space, drag the unzipped folder into Terminal and press Return.
3. Run `bash Build.command`. This downloads the pinned JUCE 8.0.6 source, builds both Intel and Apple Silicon code, tests the DSP, checks both architectures, ad hoc signs the local build, installs it for your account and runs Apple's AU validator. Allow several minutes and a few GB of disk space. No administrator access is needed for the component. The build requires internet access the first time. The plug-in has no activation or network requirement.
4. Look for Apple's validation pass before opening Logic. Insert **Audio FX → Audio Units → BA → BA Tape** on a mono or stereo channel. If registration is delayed, restart the Mac and run `auval -v aufx BaTp BaAu`. Use Logic's Plug-in Manager to rescan. Keep Gatekeeper enabled. If validation fails, keep the log and avoid using the build in a production session.

The script backs up a previous local component under `~/Library/Application Support/BA Tape/Backups`. To uninstall, quit Logic, use Finder's Go to Folder with `~/Library/Audio/Plug-Ins/Components`, and move only `BA Tape.component` to the Trash. A previous backup can be copied back and renamed to that exact filename.

The GitHub Actions workflow on pushes to main and manual runs runs the local build and AU validation on macOS 15. Its artifact is for engineering checks. For public distribution, sign with Developer ID, notarize and staple a distribution package, and verify it on a clean Mac. Local ad hoc signing does not provide distribution trust.

## Quick manual

Play a representative loud section. **LEARN** switches to **SET** after 750 ms of qualifying sound. Give the gain a moment to settle. Save the project to retain that level. Choose **RELEARN** after changing the clip gain or source. Pauses and quiet passages after calibration leave the learned level alone.

- **Track** gives individual parts stronger colour. Start at 20–35% Drive. For parallel drum grit try 75–90% Drive and 25–40% Mix.
- **Master** has more headroom. Start at 30–50% on a mix bus. Listen for changes in snare attack and cymbals. Compare at equal loudness.
- **Drive** sets the operating point, knee contribution, memory and frequency weighting. At zero the audio passes through with a fixed 40-sample delay. Logic should compensate this. At 48 kHz that is 0.83 ms.
- **Mix** blends linearly from dry to processed. **Output** trims the result by up to 18 dB either way. For a null test leave Output at 0 dB and allow 20 ms after automation settles.
- **Auto Gain** estimates a slow, linked loudness match. It can take a few seconds to settle after big changes. It allows peaks above full scale. Check downstream headroom and use Output for final matching.
- **Quality** selects Eco 1×, Standard 2×, High 4× or Mastering 8×. Start at 2×. For heavy Drive or bright sources try 4× or 8×. Changes briefly fade through dry while the filters refill. Select quality before bouncing.
- **INPUT** shows the louder channel at each frequency. **ADDED** shows the nonlinear difference after Mix, Auto Gain and Output. It includes changes at the original frequencies, harmonics and intermodulation. The amber meter compares that difference to the original. Closing the editor stops FFT work and animation.
- Double-click a dial to reset. Edit the number below it to type a value. Drag the lower-right corner to resize. The six sound controls support host automation. Factory programs are exposed through the host program API. There are 15 starting points plus Default. They keep Output at unity and Auto Gain enabled. They await listening refinement.

## Developer checks

Use C++17 and CMake. The dependency-free DSP tests can also be built directly with `c++ -O3 -std=c++17 Tests/measure.cpp -o measure`.

```sh
cmake -S . -B check -DPLUGIN=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build check
ctest --test-dir check --output-on-failure
./check/measure > Results/core.csv
python3 Tests/analyse.py ./check/measure > Results/metrics.txt
```

Python requires NumPy for the offline analysis only. For the JUCE editor and session test, configure with PLUGIN enabled, then build target `smoke` and run `./build/smoke > Results/editor.csv` from the source directory. This refreshes the screenshot. Use a single-configuration CMake generator. On Linux the additional plug-in compile target is BATape_VST3. Install the standard JUCE Linux development packages. To use a local JUCE checkout, configure with `-DFETCHCONTENT_SOURCE_DIR_JUCE=/absolute/path/to/JUCE`.

JUCE 8 is available under AGPLv3 or a commercial licence. Review [JUCE's terms and third-party notices](https://github.com/juce-framework/JUCE/blob/8.0.6/LICENSE.md) and meet the applicable licensing obligations before distributing any build. JUCE source is fetched at build time with SHA-256 verification. No third-party tape implementation is included.

See [engineering notes and measured results](REPORT.md).
