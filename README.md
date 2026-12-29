# BA Clip · 0.1.0

**[Download for Intel Mac (.pkg)](https://github.com/52chick52/BA-Tape/releases/download/clip-v0.1.0-pkg/BA-Clip-Intel.pkg)** · [One-page guide](BA-Clip-Guide.pdf) · [Release and validation logs](https://github.com/52chick52/BA-Tape/releases/tag/clip-v0.1.0-pkg)

![BA Clip running on the Intel build Mac with test transients](https://github.com/52chick52/BA-Tape/releases/download/clip-v0.1.0-pkg/Clip.png)

BA Clip is a mono and stereo peak clipper for Intel Macs. Pull the white line down through the loudest hits. Mint shows the signal left after the selected curve. Coral shows the part of the input peaks that the curve removes.

## Install in Logic

BA Clip is a separate Audio Unit. The installer leaves BA Tape and BA Mix Scope in place. [Build 52589036040](https://github.com/52chick52/BA-Tape/actions/runs/52589036040) installed this package on Intel macOS 26.7.3. It passed Apple AU validation and mono and stereo rendering checks. Hands-on testing in Logic Pro 11.2 on Sequoia remains outstanding.

Quit Logic, open **BA-Clip-Intel.pkg** and follow Installer. Reopen Logic and select **Audio FX → Audio Units → BA → BA Clip**. If needed, select BA Clip in Logic’s Plug-in Manager and choose Reset & Rescan Selection. The package installs only `/Library/Audio/Plug-Ins/Components/BA Clip.component`.

This Intel preview targets macOS 12 and later. The component has an ad hoc signature. The package is unsigned and has no Apple notarization. macOS can block it. Keep security protections enabled and review [Apple’s guidance](https://support.apple.com/en-us/102445) if a warning appears. If unsure, wait for a signed build.

## Try it on a chorus

1. Leave **Output** at 0 dB and play a loud section. Start in **Hard**. Drag vertically anywhere on the graph. Hold Shift to make small moves. Double-click the line or either slider to reset it. Double-click a number at the bottom to type a value.
2. Watch **Clipped**. Start with just an occasional 1 dB on a snare. The threshold depends on your recording level, so use the amount taken off the peak as a guide.
3. Choose **Freeze** to hold five seconds of incoming peaks. Drag the line while looking at the same hits, then choose **Resume**. The audio stays live and the threshold still changes what you hear.
4. Compare at equal listening volume. Stop lowering the line if the attack gets dull or the cymbals get gritty. Output is manual gain after clipping. There is no automatic makeup gain.

| Where to insert | Starting curve | Try taking off | Listen for |
| --- | --- | ---: | --- |
| Kick or snare, after EQ, before a compressor that reacts too hard | Hard | 1–3 dB | Keep the crack. Let the compressor work less on isolated hits. |
| Drum bus, after bus compression | Hard | 0.5–2 dB | Check kick and snare together with the overheads. |
| Bass, after tone shaping | Soft | 0.5–1 dB | Catch occasional plucks. Back off if sustained low notes buzz. |
| Mix or master, after tape or EQ and before the final true-peak limiter | Hard | 0.2–0.8 dB | Trim occasional peaks. Check kick attack and cymbal clarity at matched loudness. |

These are starting points. If almost every sample is hitting the line, raise it and listen again. You do not need a clipper on every channel.

## Reading the display

- **In peak** is the highest 4× interpolated input across both channels in the displayed five seconds. It may exceed a DAW sample meter. The screen plots absolute peaks, with extra space above −24 dB.
- **Clipped** previews how much the current curve removes at the highest displayed input, before Output. The whole picture updates with the controls even when frozen. This lets you see a new setting against the same input. It does not rewrite recorded audio. Rapid automation, smoothing and filtering can make the actual sample-by-sample differences vary.
- **Out peak** measures actual output samples over the latest second of processed audio. It stays live during Freeze and can retain an earlier peak briefly after changes.
- **Hard** cuts at the line. **Soft** starts rounding about 2.5 dB below it and reaches a flat top about 1.94 dB above it. The shaded strip shows this transition. Soft can take a little off peaks just below the line.
- This is a sample clipper. Positive Output can exceed 0 dBFS. Reconstruction between samples, resampling and lossy encoding can all produce higher peaks. Check the final master with a true-peak meter and limiter.

## Implementation and developer checks

The audio path uses independent per-channel 4× linear-phase interpolation. It subtracts the interpolated signal from the clipped signal and filters that difference back to base rate. It adds the result to an exact 40-sample delay, catches any remaining sample overshoot at the threshold, then applies Output. At 48 kHz the reported delay is 0.83 ms. Bypass uses the same delay. Shape, threshold and gain changes ramp over 8 ms. The same quality is used for playback and bounce. No track audio goes to disk or a network service.

The three host parameters are Threshold (−48 to 0 dBFS), Soft (off or on) and Output (−18 to +18 dB). Freeze affects the editor only. The processor starts at 0 dBFS with Hard selected. Above-threshold signals and intersample excursions can clip even at the default setting.

Use a C++17 compiler and CMake 3.22 or later. The offline signal checks need Python and NumPy. Neither is needed to run the plug-in.

```sh
cmake -S . -B dsp -DPLUGIN=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build dsp
ctest --test-dir dsp --output-on-failure
python3 Tests/signals.py ./dsp/measure Results
```

On a Mac with Xcode command line tools, use the build and packaging steps in [.github/workflows/clip.yml](.github/workflows/clip.yml). CMake downloads JUCE 8.0.6 and checks its archive hash. See [JUCE licensing](https://github.com/juce-framework/JUCE/blob/8.0.6/LICENSE.md) for the AGPLv3 and commercial options and third-party notices.

[Read the measurement notes](MEASUREMENTS.md) for the signal test conditions and the tradeoff between peak control and alias rejection.
