# BA Tape II engineering report

## 0.2.0 · Intel preview

[Installer build](https://github.com/52chick52/BA-Tape/actions/runs/52079170870) · [Signal tests](https://github.com/52chick52/BA-Tape/actions/runs/52079170872) · [Release logs and checksum](https://github.com/52chick52/BA-Tape/releases/tag/v0.2.0-pkg)

BA Tape II intentionally changes the sound. It uses `aufx BaT2 BaAu` and `audio.ba.tape2`. Installing the package leaves the old `BA Tape.component` and its identity in place. Existing projects still require the original component. The new processor loaded a test state and learned calibration from 0.1.1 in the JUCE harness. Logic does not automatically migrate sessions between these two AU identities.

### What changed

The aim was to keep the weight of a driven track while reducing rough interaction between strong low notes and the top end. Before saturation, a low shelf centred around 155 Hz reduces the field seen by deep bass. The treble boost is much smaller than in 0.1.1. The inverse shelving stage acts on the nonlinear difference. A second, broader saturation curve contributes more in Master, which uses a lower field strength and less of that difference.

The first curve uses the function `f(z) = z / sqrt(1 + z²)` with a small asymmetry. The model offsets its argument by 0.028, subtracts the resting value and normalizes the slope at zero. Its analytic first antiderivative is evaluated between consecutive samples using a rationalized divided difference. This introduces even as well as odd harmonics. A bounded state follows the average magnetic response. Movement in the direction of the remaining gap accelerates the state change. A large state temporarily reduces subsequent drive. The 4 Hz DC rejection stage affects only the nonlinear difference. The reported tail is 0.5 seconds.

This is an original magnetic-memory approximation. It does not solve the full Jiles–Atherton equations. No physical deck was measured. A blind listening comparison would be needed to establish preference against other tape plug-ins. No performance on a particular song follows from these tests.

### Signal comparisons

The comparison uses fresh Linux x86_64 Release builds of the [0.1.1 source](https://github.com/52chick52/BA-Tape/commit/57cc6e2b557583088c3ff6c91406ee0e6c82ac01) and [II](https://github.com/52chick52/BA-Tape/commit/a6f7fbaa5602ffab6f919cc5a594129d0a841a47). Settings were 48 kHz, mono, 2× quality, 100% wet, 0 dB Output, Auto Gain off unless stated. Each run starts with two seconds of a 1 kHz sine at −18 dBFS RMS to fix the input calibration. Each test segment gets a 100 ms lead-in before the one-second Fourier measurement.

To control for saturation strength, a binary search matches the third harmonic of that 1 kHz signal within 0.01 dB. This controls one aspect of the timbre. The levels of the other harmonics can differ. [Matched tests](Results/II/matched.csv) and [equal Drive tests](Results/II/tones.csv) are both available.

| Metric | Original Track 75% | II Track 80.994% |
| --- | ---: | ---: |
| Third harmonic relative to the 1 kHz fundamental | −18.700 dBc | −18.702 dBc |
| Harmonics 7 through 20 together | −39.30 dBc | −42.46 dBc |
| Sidebands around 7 kHz from 60 Hz bass, 4 to 1 amplitude ratio | −5.00 dBc | −9.42 dBc |
| In-band residual, 10,007 Hz tone, 20 Hz to 20 kHz | −65.11 dBc | −73.20 dBc |
| Crest factor change on an exponentially decaying three-tone burst | −4.64 dB | −3.77 dB |
| THD at −18 dBFS RMS | 12.07% | 11.96% |
| THD after raising the sine to −6 dBFS RMS | 15.39% | 21.06% |

The [Drive sweep](Results/II/drive.csv) measured the second through twentieth harmonics of a calibrated 1 kHz tone. Total harmonic distortion rose at every 1% Drive increment in both modes. The tiny reading at zero is the numerical floor of the 32-bit input tone. The samples themselves pass unchanged apart from the fixed delay.

**Tradeoff.** Strong sustained notes after learning can distort more in II. At the same 75% Track Drive and −6 dBFS RMS, THD was 19.08% in II and 15.39% in 0.1.1. Back off Drive, blend in dry signal or use Master if a loud chorus gets rough. At 50% Drive and the calibration level the new Track measured 4.49% THD and Master measured 0.21%.

**Wider check.** The [frequency sweep](Results/II/sweep.csv) combines five low frequencies (47–233 Hz), four high frequencies (3,103–9,913 Hz) and two amplitude ratios (equal and four to one) at five matched settings. For each signal we sum the power of eight pairs of sidebands at multiples of the low frequency either side of the high tone, relative to that tone. This measures selected intermodulation products. Sideband levels decreased in 198 of 200 tests by a median of 1.51 dB across the full set. Both exceptions used equal amplitudes, the highest Track pair and 233 Hz bass. The increases were 0.27 and 0.48 dB. These figures do not measure audibility or musical quality.

**Aliasing and DC.** The separate [quality test](Results/II/alias.csv) uses 10,007 Hz, 0.2 peak, Track at 85% and 48 kHz. At this sample rate H2 is a real 20,014 Hz component. It is now measured separately from folded products. Across 1×, 2×, 4× and 8× the energy outside the fundamental and H2 was −38.08, −74.84, −95.93 and −108.67 dBc. Use 2× or higher for bright inputs. The [decay test](Results/II/decay.csv) ran 48 combinations of sample rate, mode and quality with Drive at 100%. The largest absolute average offset on a steady sine was below −123 dBFS. The largest sample after half a second of silence following an asymmetric burst was below −141 dBFS. The Linux DSP harness also passed GCC 14.2 AddressSanitizer and UndefinedBehaviorSanitizer checks with leak detection disabled.

[Frequency response](Results/II/response.csv) · [Sines](Results/II/sines.csv) · [Dynamics and Auto Gain](Results/II/dynamics.csv). Mode 0 is Track, mode 1 is Master. The first two tables use fundamental gain. Loudness matching is an estimate. For example, at 80% Track Drive, a sudden level step still read 1.38 dB low over the last second of the three-second test.

### Apple build and CPU

The package installed on Intel macOS 26.7.3. Apple auval passed and the registered Audio Unit rendered at 48 kHz in mono and stereo. Each layout passed a bit-exact dry comparison for 500 blocks with 40 samples of delay. Driven renders produced a third harmonic. The tests verified calibration, all 15 presets plus Default, bypass and offline rendering in the JUCE harness. Logic Pro 11.2 on Sequoia and installation on a 2018 MacBook Pro remain untested. The component is ad hoc signed, the installer is unsigned and there is no Apple notarization.

Installer SHA-256 `d18c99b575deca78af0bc2444c2868b2738818d0a7a5cd458c6ce487bc28f0ad`

Each pair below shows **0.1.1 → II** in percent of one core, lower is better. The [audio-only comparison](https://github.com/52chick52/BA-Tape/releases/download/v0.2.0-pkg/compare.csv) used one stereo instance at 48 kHz, 128 frames and 65% Drive, Auto Gain on, after calibration. The dry case sets Drive to zero. Results use the median of eight three-second CPU measurements in alternating order.

| Quality | Track | Master | Dry |
| --- | ---: | ---: | ---: |
| 1× | 0.558% → 0.633% | 0.567% → 0.634% | 0.019% → 0.019% |
| 2× | 1.175% → 1.327% | 1.206% → 1.341% | 0.018% → 0.018% |
| 4× | 2.178% → 2.429% | 2.271% → 2.542% | 0.019% → 0.019% |
| 8× | 4.143% → 4.738% | 4.149% → 4.793% | 0.018% → 0.018% |

The [previous editor](https://github.com/52chick52/BA-Tape/releases/download/v0.2.0-pkg/editor-before.csv) and [new editor](https://github.com/52chick52/BA-Tape/releases/download/v0.2.0-pkg/editor.csv) benchmarks also test 1×, 4× and 8×. These 2× figures use the Vocal Density preset with fixed calibration. They measure elapsed time for one second of sequential audio and optional offscreen drawing across all instances. A figure above 100% exceeds the time available on one core. Logic can schedule audio and UI separately. These short runs can fluctuate.

| Instances | All windows closed | All windows open |
| --- | ---: | ---: |
| 1 stereo | 0.87% → 0.86% | 5.03% → 4.89% |
| 10 mono | 4.09% → 4.38% | 30.47% → 41.79% |
| 24 mono | 10.67% → 10.51% | 55.86% → 71.46% |
| 40 mono | 16.11% → 16.94% | 95.38% → 229.43% |

### Reproducing the comparison

Run these commands from the root of a fresh checkout with full history and NumPy available. The scripts label rows with the executable paths. Archived CSVs shorten those labels to 0.1.1 and II.

```sh
mkdir -p old
git archive 57cc6e2b557583088c3ff6c91406ee0e6c82ac01 Source Tests/measure.cpp | tar -x -C old
c++ -std=c++17 -DNDEBUG -O3 old/Tests/measure.cpp -o old/measure
c++ -std=c++17 -DNDEBUG -O3 Tests/measure.cpp -o ii
python3 Measurements/tones.py old/measure ./ii > tones.csv
python3 Measurements/match.py old/measure ./ii > matched.csv
python3 Measurements/sidebands.py matched.csv old/measure ./ii > sweep.csv
python3 Measurements/decay.py ./ii > decay.csv
python3 Measurements/drive.py ./ii > drive.csv
mkdir -p signal-check
(cd signal-check && python3 ../Tests/analyse.py ../ii)
```

## Historical reports for the original BA Tape

The sections below and older files directly under Results describe earlier versions. The current signal results are in [Results/II](Results/II).

## 0.1.1 update

[Build 51984440439](https://github.com/52chick52/BA-Tape/actions/runs/51984440439) ran on Intel macOS 26.7.3. The downloaded package SHA-256 was `1d2952ad08b26e76b0bc3ad87efbeb0ba926af6b2ee91828651b96346888ca13`. The package installed, Apple auval passed, and the installed AU rendered mono and stereo at 48 kHz. Each layout passed 500 bit-exact zero-Drive blocks and generated the expected third harmonic under Drive. The new JUCE processor restored a Vocal Density state and its calibration saved by the previous processor. Logic Pro 11.2 on a 2018 Intel MacBook Pro and hardware or commercial tape listening comparisons are still untested.

**Audio and speed.** The tape curves and 40-sample delay are unchanged. This version moves stable settings out of the sample loop, uses four-lane Intel SSE2 filter arithmetic and accelerates dry processing. A matched test against release commit `b1acaa3` found zero bit differences in 47,274,300 output and 5,802,300 analyser residual samples. At 48 kHz, 128 frames and 2×, stereo Track took 1.824% of one core before and 1.141% after. Master took 1.839% before and 1.111% after. Each number is the median audio CPU time across eight alternating three-second trials at 65% Drive after learning. [Full comparison](https://github.com/52chick52/BA-Tape/releases/download/v0.1.1-pkg/compare.csv)

**Editor.** The reels share cached frames, the display skips idle FFTs and the renderer draws one input silhouette plus measured amber peaks. The [old](https://github.com/52chick52/BA-Tape/releases/download/v0.1.1-pkg/editor-before.csv) and [new](https://github.com/52chick52/BA-Tape/releases/download/v0.1.1-pkg/editor.csv) matched JUCE tests start at unity calibration. At 2× a stereo instance with the editor open went from 9.36% to 3.75% of one core. This short test includes offscreen graphics and audio in sequence. A few 1× cases ran slower, including the single open editor. Avoid extrapolating these wall-clock results to a particular Logic project. The test button creates a separate 5,120-sample simulation, analyses the last 4,096 samples and reuses the result until a setting changes. Its brief burst may differ from long-running Auto Gain. The test does not alter live audio or calibration. Harmonic numbering requires a dominant narrow tone. On music the peaks represent a selection of strong nonlinear changes and cannot identify every newly generated frequency.

**Response.** At 50% Drive after fixed calibration, a 1 kHz tone at −30, −18 and −6 dBFS RMS produced 0.48%, 4.62% and 9.17% THD in Track. Master measured 0.013%, 0.196% and 1.816%. These Linux tests use 48 kHz, 2×, fully wet, Auto Gain off. Run `python3 Measurements/levels.py ./check/measure` for the [full sweep](Results/levels-0.1.1.csv). This demonstrates level-dependent saturation. Authenticity against a real tape deck requires measured reference audio.

## Previous baseline and design notes

### What was measured

These are synthetic signal tests on Linux x86-64. The JUCE smoke test exercised the C++ processor and offscreen editor directly. No recording of a particular machine was used. The tables cover the portable processor. For Apple builds and AU validation, check the corresponding release logs. Testing in Logic Pro 11.2 on a physical 2018 MacBook Pro, musical listening tests and notarization remain outstanding.

### Signal model

An emphasis network combines a 145 Hz low-pass and the complement of a 3.2 kHz low-pass with the input. Drive and mode determine their coefficients. Track pushes low and high frequencies harder. Master reduces LF excitation and applies less HF emphasis. A bounded state follows magnetisation with a 760 Hz relaxation pole at the internal rate. Its squared magnitude modulates the effective field, preserving polarity symmetry. This produces dynamic memory and predominantly odd harmonics. It does not simulate persistent domains or solve the Jiles–Atherton equations. Those equations model reversible and irreversible magnetisation around an anhysteretic response and require material parameters, including coupling and pinning, unavailable here. The relaxation state decays at silence. There is no simulated transport noise or measured head response.

For field z, the two knees use z / sqrt(1 + (z/k)²), with k = 1 and 2. Both have unity slope at zero. Master weights the broader knee more strongly, uses a smaller field multiplier and mixes less nonlinear difference. The first antiderivative is k² sqrt(1 + (z/k)²). Rationalising its divided difference avoids dividing by tiny changes in field. The calculation subtracts the corresponding linear midpoint before downsampling. Because interpolation, playback filtering, delay and scaling are linear for a given state, filtering this difference implements the matched subtraction without duplicating the filters. The linear reference at the output is the delayed input times Output and the blended Auto Gain multiplier. ADDED equals the actual output less that reference up to floating-point rounding. The nonlinear difference includes changes at the fundamental.

The 1× path centres adjacent midpoint residuals. Other rates use Blackman-windowed polyphase sinc interpolation and decimation with 25, 33 and 41 coefficients per phase. Decimation includes a half-internal-sample offset for the antiderivative and a 0.93 Nyquist cutoff. The inverse emphasis stage decodes the difference. Padding yields a constant 40 samples. The transition band and midpoint integration reduce the effect near Nyquist, particularly at 1×. Quality changes fade to dry for a filter reset, hold dry for 40 samples and fade back. Control smoothing is 20 ms. At settled zero Drive or Mix the model sleeps and only the delayed input and Output are used.

Calibration pools stereo mean-square energy in 75 accepted 10 ms windows above −60 dBFS RMS, targets −18 dBFS and clamps trim to ±24 dB. It interpolates to the new trim over 320 ms and reverses the field gain on the difference. Loudness matching uses linked energies with a mild high shelf, 450 ms energy and gain time constants, and a 0.5–6× bound. This is a weighted energy estimate. It cannot guarantee equal LUFS on arbitrary material. The continuous estimate can move after a major change of dynamics. Learned trim persists in state. Auto Gain history and filter transients restart on reset.

The 20 Hz display timer reads a bounded single-producer FIFO. A 4096-sample Hann FFT runs separately per channel and signal, with maximum channel magnitudes plotted on a logarithmic axis. Bin spacing is 11.72 Hz at 48 kHz and 46.88 Hz at 192 kHz. At high rates, low bass peaks cannot be resolved individually. Overloaded displays can drop frames without stalling audio. The meter uses residual/input energy with separate attack and release. No FFT or drawing runs with the editor closed.

### Bench results

[All sine measurements](Results/sines.csv) include 100, 1000 and 5000 Hz at −36, −18 and −3 dBFS peak. Mode 0 means Track, mode 1 means Master. Drive in the CSV is a fraction. Signals last three seconds at 48 kHz. Spectra use the final coherent second with Auto Gain off, 100% Mix and 2× unless specified. THD sums in-band harmonic bins above the fundamental, including any coincident aliases. The 5 kHz fifth harmonic exceeds Nyquist and is left blank.

| Drive | Track THD at 1 kHz | Master THD at 1 kHz |
|---|---:|---:|
| 10% | 0.0526% | 0.0070% |
| 30% | 1.007% | 0.0521% |
| 60% | 7.36% | 0.333% |
| 100% | 21.02% | 1.469% |

At −18 dBFS peak and full Drive the third harmonic measured −14.23 dBc in Track and −36.68 dBc in Master. For simultaneous 700 and 1900 Hz tones at 0.15 peak each and 80% Drive, the 500 and 3100 Hz IM3 pair measured −16.25 and −39.02 dBc respectively relative to the input-frequency pair in the output.

[Response](Results/response.csv) is the fundamental gain of separately calibrated 0.2 peak tones. At 80% Drive, Track measured −6.77, −5.65 and −3.75 dB at 20 Hz, 1 kHz and 20 kHz. Master measured −0.19, −0.22 and −0.14 dB. This is a level-dependent measurement. The dry null check compares float samples directly.

[Alias stress test](Results/alias.csv) uses 10007 Hz, 0.2 peak, 85% Track. All harmonics above the fundamental exceed Nyquist. Total remaining energy includes aliases and numerical noise. It fell at every step, although individual alias bins did not all decrease. Results depend on proximity to the decimator transition band.

| Quality | Total nonfundamental dBc | Folded third dBc |
|---|---:|---:|
| 1× | −34.97 | −36.28 |
| 2× | −59.21 | −98.63 |
| 4× | −83.00 | −93.38 |
| 8× | −105.51 | −105.60 |

[Dynamics](Results/dynamics.csv) covers repeated impulses, steady and stepped sines, decaying high-crest bursts, seeded broadband noise and two tones. At 80% Drive, compensated steady RMS was within 0.02 dB in both modes. The abrupt fivefold amplitude step still left a −1.51 dB final-second mismatch in Track. Bursts measured +0.64 dB. Calibration cancelled input scale changes of 0.125× and 4× for a 1 kHz sine within the −200 dB reporting floor. This does not extend past the clamp or gate.

The C++ tests check exact dry equality at Drive zero and Mix zero with input up to ±8, mono/stereo, six common rates from 44.1 to 192 kHz, and blocks of 1, 32, 127 and 1024. Additional automation tests switch banks midstream and return to dry. Python checks half Mix against the arithmetic mean. The JUCE smoke test checks state recall, a stereo anti-phase sine's third harmonic in ADDED, a bypassed impulse after reset, a matching initial offline block, silence rejection and relearning.

### CPU and editor load

[Processor plus editor](Results/editor.csv) measures elapsed time divided by one second of simulated 48 kHz audio at 128 frames, in percent of one core. AMD EPYC 9V74 Linux VM, GCC 14, application code at -O3 and JUCE modules at -O1. Each cell gives **closed / all editors open**. Vocal Density, changing Quality only. Open runs include simulated playing transport, 20 timer ticks and software rendering of a 1100 × 300 region per editor. Runs exclude construction, initial panel caching, DAW and OS compositing. They serialize GUI and audio work. Above 100% means over one second of work. These short wall-clock measurements are sensitive to scheduling. They are not real-time deadline guarantees.

| Quality | 1 stereo | 10 mono | 24 mono | 40 mono |
|---|---:|---:|---:|---:|
| 1× | 0.31 / 5.17 | 2.17 / 74.40 | 7.09 / 158.89 | 12.06 / 229.73 |
| 2× | 0.97 / 5.36 | 5.60 / 73.32 | 12.45 / 135.68 | 20.62 / 225.67 |
| 4× | 1.50 / 5.98 | 11.69 / 59.02 | 23.78 / 175.06 | 31.91 / 266.68 |
| 8× | 2.76 / 6.84 | 14.03 / 68.16 | 34.87 / 167.56 | 60.97 / 297.64 |

Close unused editors in large sessions. [Core-only measurements](Results/core.csv) use 65% Drive, fully wet, without JUCE. Results are separate runs. Rebenchmark on a 2018 MacBook Pro with Logic's performance meters, actual project audio and thermal load.

### Research scope

- [Parker, Zavalishin and Le Bivic, DAFx 2016](https://dafx16.vutbr.cz/dafxpapers/20-DAFx-16_paper_41-PN.pdf). Reviewed the continuous-time convolution approach, first antiderivative, delay and filtering trade-offs.
- [Chowdhury, DAFx 2019, author PDF](https://github.com/jatinchowdhury18/AnalogTapeModel/blob/master/Paper/420_paper.pdf). The paper separates the record head, history-dependent magnetisation and playback losses. The full Jiles–Atherton treatment uses physical parameters for pinning, coupling and the reversible fraction. This project uses a relaxing state and record/playback emphasis for the nonlinear difference. It does not solve those material equations or reproduce a measured tape machine.
- [Werner and Azelborn, DAFx 2023, proceedings](https://dafx23.create.aau.dk/wp-content/uploads/2023/09/DAFX23_Proceedings.pdf), “Antialiasing Piecewise Polynomial Waveshapers.” The paper treats antiderivatives across piecewise segments. Here the two analytic curves have continuous primitives, so the rationalised difference needs no segment lookup. No third-party tape source was incorporated.

### Extended verification

[Clang 18 on Ubuntu](https://github.com/52chick52/BA-Tape/actions/runs/51872766985) passed CTest and the NumPy signal checks. Separate JUCE processor tests on Linux checked all 16 program states including Default, calibration recall, a 5,120-frame offline comparison per program, 48 dry-path rate/layout/quality combinations and blocks from 1 to 8,192 frames. A separate analyser test compared the input and residual third-harmonic bins to a direct Hann-windowed transform across 192 cases. It used opposite-polarity stereo, different Mix and Output values and disabled Auto Gain. The absolute tolerance was 0.00001 linear amplitude. See [recall.cpp](Tests/recall.cpp) and [verifyfft.cpp](Tests/verifyfft.cpp).

### Intel AU validation

[Build 51935351879](https://github.com/52chick52/BA-Tape/actions/runs/51935351879) ran on a native x86_64 macOS 26.7.3 runner with Xcode 26.6 and CMake 4.4.3. It compiled the Intel AU with a macOS 12.0 deployment target, passed CTest, recalled all 16 program states, checked the analyser and installed the preview package. Apple’s auval passed for aufx BaTp BaAu. At 48 kHz each of mono and stereo passed 500 latency-aligned dry blocks, including samples over 0 dBFS. Both produced a −36.05 dBFS third harmonic from a driven 1 kHz tone. The [release assets](https://github.com/52chick52/BA-Tape/releases/tag/v0.1.0-pkg) include the logs and SHA-256 checksum. The downloaded package matched the checksum and contained the x86_64 AU in the expected system location.

[Mac CPU measurements](Results/intel-mac.csv) use the same serial processor and offscreen editor test as the Linux runs. The following figures are closed / all editors open, as a percentage of one core. The 8× setting exceeded the serial audio time budget for 40 mono instances with editors closed. Start with 2× and close unused editors. These are short benchmarks on a hosted Intel Mac, with no guarantee of a specific Logic track count.

| Quality | 1 stereo | 10 mono | 24 mono | 40 mono |
|---|---:|---:|---:|---:|
| 1× | 1.05 / 10.72 | 5.14 / 113.45 | 11.96 / 288.40 | 17.84 / 591.45 |
| 2× | 1.82 / 12.99 | 10.25 / 118.37 | 22.35 / 262.76 | 29.51 / 463.51 |
| 4× | 2.65 / 11.04 | 14.07 / 91.25 | 28.61 / 261.56 | 51.90 / 449.00 |
| 8× | 5.75 / 19.84 | 24.29 / 106.06 | 55.12 / 284.89 | 105.01 / 568.18 |

### Release checks outstanding

Install the published Intel package on macOS Sequoia and rescan it in Logic Pro 11.2. A universal build would need separate validation of both architectures. Confirm host program listing, automation, Retina resizing, transport stop, session recall and host latency compensation with parallel dry tracks. Bounce identical pre-rolled sections offline and in real time, including bypass changes. Test 32–1024 frame buffers under realistic project load. Audition and refine every preset with level-matched vocals, bass, guitars, drums and full mixes. Complete Developer ID signing, notarization and a clean-machine installation test before distributing binaries.

### Build verification

CMake 3.31.6 configured the dependency-free tests and the JUCE 8.0.6 Linux project. Both project translation units compiled with the generated build rules. The offscreen smoke executable was linked directly against locally compiled JUCE modules. The core CTest passed. The DSP harness also passed GCC AddressSanitizer and UndefinedBehaviorSanitizer with leak detection disabled. LeakSanitizer could not operate under process tracing. No leak-test result is claimed.

### Fresh CPU run

[Repeat CPU measurements](Results/editor-linux-recheck.csv) used all JUCE 8.0.6 modules and the processor compiled at -O3 with GCC 14.2 on an AMD EPYC 9V74 Linux virtual machine. At 2× the single stereo instance took 1.36% with the editor closed and 8.19% with it open. Forty mono instances took 31.60% closed and 349.36% with every editor painting in sequence. This is elapsed time relative to one second of audio, including editor work when open. Host scheduling and hardware affect these short runs.
