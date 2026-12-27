# BA Tape II · 0.2.0 preview

**[Download the Intel Mac installer](https://github.com/52chick52/BA-Tape/releases/download/v0.2.0-pkg/BA-Tape-II-Intel.pkg)** · [Checksums and validation logs](https://github.com/52chick52/BA-Tape/releases/tag/v0.2.0-pkg) · [Measured changes](REPORT.md)

BA Tape II is a tape-inspired saturation Audio Unit with two modes. Track can round off a vocal or heavily saturate a drum bus. Master gives you more headroom for a full mix. The new model lets low notes hit the tape less hard, adds a quiet second harmonic and changes how peaks affect the following notes. Try it on cymbals over a busy kick pattern.

![BA Tape II running the silent 1 kHz test on an Intel Mac](https://github.com/52chick52/BA-Tape/releases/download/v0.2.0-pkg/Tone.png)

## Installing in Logic Pro

1. Quit Logic. **Leave the original BA Tape installed.** BA Tape II has a separate name and Audio Unit ID. Your existing sessions can keep using the [original 0.1.1](https://github.com/52chick52/BA-Tape/releases/tag/v0.1.1-pkg).
2. Open **BA-Tape-II-Intel.pkg** and follow Installer. Reopen Logic, then select **Audio FX → Audio Units → BA → BA Tape II**. If missing, open Logic Pro → Settings → Plug-in Manager, select BA Tape II and choose Reset & Rescan Selection.
3. Loop a loud chorus with one version active. Try Track at 30% on vocals, Track at 70% with Mix down at 30% on drums, or Master at 35% on the mix. Let Auto Gain settle and use Output to match bypass loudness by ear. Listen for snare attack and vocal definition.

[Build 52079170870](https://github.com/52chick52/BA-Tape/actions/runs/52079170870) installed the package on an Intel Mac running macOS 26.7.3. Apple AU validation and mono and stereo render checks passed. The installer targets Intel macOS 12 or later. Logic Pro 11.2 on Sequoia still needs hands-on testing.

The component has an ad hoc signature. The package is unsigned and Apple has not notarized it. macOS can block installation. Keep system security enabled. See [Apple's guidance](https://support.apple.com/en-us/102445) for reviewing a specific download. If the origin or warning is unclear, stop and wait for a signed release.

The package places `BA Tape II.component` in `/Library/Audio/Plug-Ins/Components`. A second copy of II in `~/Library/Audio/Plug-Ins/Components` may take precedence. Keep one copy of II. To uninstall II, quit Logic and move only `BA Tape II.component` out of the Components folder.

## Optional local build for developers

1. Quit Logic. Install Apple's Xcode Command Line Tools by running `xcode-select --install` in Terminal if needed. Install [CMake](https://cmake.org/download/) in Applications. Use version 3.22 or newer.
2. Unzip the folder. Open Terminal, type `cd ` including the space, drag the unzipped folder into Terminal and press Return.
3. Run `bash Build.command`. This downloads the pinned JUCE 8.0.6 source, builds both Intel and Apple Silicon code, tests the DSP, checks both architectures, ad hoc signs the local build, installs it for your account and runs Apple's AU validator. Allow several minutes and a few GB of disk space. No administrator access is needed for the component. The build requires internet access the first time. The plug-in has no activation or network requirement.
4. Look for Apple's validation pass before opening Logic. Insert **Audio FX → Audio Units → BA → BA Tape II** on a mono or stereo channel. If registration is delayed, restart the Mac and run `auval -v aufx BaT2 BaAu`. Use Logic's Plug-in Manager to rescan. Keep Gatekeeper enabled. If validation fails, keep the log and avoid using the build in a production session.

The script backs up a previous local component under `~/Library/Application Support/BA Tape II/Backups`. To uninstall, quit Logic, use Finder's Go to Folder with `~/Library/Audio/Plug-Ins/Components`, and move only `BA Tape II.component` to the Trash. A previous backup can be copied back and renamed to that exact filename.

## How the package is checked

The [installer workflow](.github/workflows/installer.yml) builds an x86_64 Release with a macOS 12 deployment target and JUCE 8.0.6. It checks the DSP and editor, verifies the AU identifier and architecture, stages a non-relocatable system component and inspects the package. The job installs the package on the runner, compares the installed executable with the signed build, runs Apple's validator and renders mono and stereo through the registered AU. Publication requires these checks to pass. The preview release includes a SHA-256 checksum and logs. A separate [Linux job](.github/workflows/dsp.yml) can check the portable audio core while Mac capacity is unavailable.

## Quick manual

Play a representative loud section. **LEARN** switches to **SET** after 750 ms of qualifying sound. Give the gain a moment to settle. Save the project to retain that level. Choose **RELEARN** after changing the clip gain or source. Pauses and quiet passages after calibration leave the learned level alone.

- **Track** gives individual parts stronger colour. Start at 20–35% Drive. For parallel drum grit try 60–80% Drive and 25–40% Mix.
- **Master** has more headroom. Start at 30–50% on a mix bus. Listen for changes in snare attack and cymbals. Compare at equal loudness.
- **Drive** sets the operating point, knee contribution, memory and frequency weighting. At zero the audio passes through with a fixed 40-sample delay. Logic should compensate this. At 48 kHz that is 0.83 ms.
- **Mix** blends linearly from dry to processed. **Output** trims the result by up to 18 dB either way. For a null test leave Output at 0 dB and allow 20 ms after automation settles.
- **Auto Gain** estimates a slow, linked loudness match. It can take a few seconds to settle after big changes. It allows peaks above full scale. Check downstream headroom and use Output for final matching.
- **Quality** selects Eco 1×, Standard 2×, High 4× or Mastering 8×. Start at 2×. For heavy Drive or bright sources try 4× or 8×. Changes briefly fade through dry while the filters refill. Select quality before bouncing.
- **1 kHz test** runs a silent −18 dBFS RMS sine burst through a separate copy of the tape model. Turn up Drive and watch H2 at 2 kHz, H3 at 3 kHz and H5 at 5 kHz. The test has its own calibration. It works with Logic stopped and never enters the playing track. Changes you make to the actual controls still affect playback. Click the button again to return to live analysis.
- **INPUT** shows the louder channel at each frequency. **ADDED** highlights strong peaks in the nonlinear difference after Mix and gain. It suppresses peaks that simply follow the input and labels harmonics only for a clear single tone. On music the peaks can include intermodulation and changes to existing frequencies. The small meter compares the overall nonlinear difference with the input. Closing the editor stops FFT work and animation.
- Double-click a dial to reset. Edit the number below it to type a value. Drag the lower-right corner to resize. The six sound controls support host automation. Factory programs are exposed through the host program API. There are 15 starting points plus Default. They keep Output at unity and Auto Gain enabled. They await listening refinement.

## Developer checks

Use C++17 and CMake. The dependency-free DSP tests can also be built directly with `c++ -O3 -std=c++17 Tests/measure.cpp -o measure`.

```sh
cmake -S . -B check -DPLUGIN=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build check
ctest --test-dir check --output-on-failure
mkdir -p check/Results
./check/measure > check/Results/core.csv
(cd check && python3 ../Tests/analyse.py ./measure > Results/metrics.txt)
```

Python requires NumPy for the offline analysis only. For JUCE checks configure with PLUGIN enabled and build the explicit test targets. Run the following from a new build directory to keep generated screenshots separate from the repository.

```sh
cmake -S .. -B . -DCMAKE_BUILD_TYPE=Release
cmake --build . --target smoke recall verifyfft display --parallel 3
./recall
./verifyfft > fft.csv
./display
./smoke > editor.csv
```

The recall test covers all factory programs and compensated transparency. The FFT test compares analyser bins with an independent Fourier sum. The smoke test saves an editor snapshot and benchmarks closed and open editors. Use a single-configuration CMake generator. On Linux the additional plug-in compile target is BATape_VST3. Install the standard JUCE Linux development packages. To use a local JUCE checkout, configure with `-DFETCHCONTENT_SOURCE_DIR_JUCE=/absolute/path/to/JUCE`.

JUCE 8 is available under AGPLv3 or a commercial licence. Review [JUCE's terms and third-party notices](https://github.com/juce-framework/JUCE/blob/8.0.6/LICENSE.md) and meet the applicable licensing obligations before distributing any build. JUCE source is fetched at build time with SHA-256 verification. No third-party tape implementation is included.

See [engineering notes and measured results](REPORT.md).
