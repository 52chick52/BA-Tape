# BA Clip 0.1.0 · engineering notes

## Signal behaviour

The threshold sets the maximum sample magnitude before Output. At 0 dB Output the sample ceiling follows the line. A sample-perfect null is expected when the oversampled signal stays below the clipping region for the entire test, with Output at unity. A signal with samples near the line can have higher peaks between them. The processor tests at four times the host rate before applying its curve.

For magnitude x and limit T, Hard uses min(x,T). Soft is linear below 0.75 T. From 0.75 T to 1.25 T the output magnitude is x − (x − 0.75 T)² / T. It reaches T with zero slope at the top of the knee. Both curves preserve sign. Soft begins to round a little before the line and can remove more of the original peak at the same threshold. The two channels share settings and have separate audio paths.

The interpolation and synthesis filters are polyphase windowed sinc filters. Each has a 20-sample group delay. Filtering only the clipped difference preserves exact dry samples in the absence of clipping. Near clipped transients the finite filters can affect neighbouring samples. The final sample guard prevents filter overshoot from exceeding the threshold before Output. At high drive it trades some alias rejection for a firm sample ceiling. This design has no automatic makeup, envelope, look-ahead gain control, or true-peak guarantee.

## Reproducible checks

The CSV files here were measured on Linux x86_64 using the C++ core and NumPy. The sample rates are 44.1, 48, 88.2, 96, 176.4 and 192 kHz. Both curves use a −12 dBFS threshold. All results apply to these probes and settings.

- [Transfer curve](Results/curve.csv) verifies the linear region, knee and saturation at both polarities and eleven input levels. At the threshold amplitude the Soft output is 93.75% of the input, about 0.56 dB lower.
- [Response](Results/response.csv) uses a low-level set of tones from 20 Hz to 20 kHz. The delayed samples matched the input exactly with both curves.
- [Sine waves](Results/tones.csv) measures 997 Hz at three levels, checks DC and verifies harmonic distortion. At 48 kHz with −6 dBFS peak input, H3 was −12.94 dBc in Hard and −13.14 dBc in Soft.
- [Transient response](Results/transients.csv) covers an impulse, a 10 ms pulse and a decaying 100 Hz burst. No tested output sample exceeded the threshold beyond numerical tolerance. A separate check confirms that ±6 dB Output scales the result after clipping.
- [Folded energy](Results/folded.csv) measures 20 Hz to 20 kHz excluding the 10,007 Hz carrier on a one-second coherent FFT. With a 0.5 peak amplitude at 48 kHz, the hard curve reduced folded components plus noise by 9.23 dB compared with simple sample clipping. A development version without the final guard reduced this by 33.14 dB, but let isolated impulses overshoot by up to 4.44 dB. Heavy clipping can still produce audible distortion.

The C++ suite checks odd and small block lengths, automation, exact delayed bypass even above full scale, stereo channel isolation and stability. The JUCE processor test exercises the editor, graph dragging and scaling, fine adjustment, resetting, typed values, frozen history, output metering, recall and deterministic offline rendering. Its screenshot uses generated test transients through the actual processor. A 25-frame offscreen paint benchmark and a closed-editor benchmark run outside a DAW, so the reported elapsed times can vary with other work on the build machine.
