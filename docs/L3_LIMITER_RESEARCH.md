# CUE RACK LIMITER — multiband maximizer (L3-style) research notes

The CUE RACK limiter was reworked from a single-band look-ahead brickwall into
a **multiband maximizer** modelled on the Waves **L3 Multimaximizer**.

## What defines the L3

- **Multiband peak limiting.** The L3 splits the spectrum into **five bands**
  using **linear-phase** crossover filters, rather than limiting the full band
  at once. This stops a loud low end from pumping the highs.
- **PLMixer ("Peak Limiting Mixer").** Instead of independent per-band
  limiters, a patented auto-summing engine decides—by psychoacoustic
  criteria—how much attenuation each band should take so that all available
  headroom is used and inter-modulation is minimised, while a **single master
  threshold** and brickwall ceiling are maintained.
- **ARC (Automatic Release Control).** Release adapts to the program, reacting
  to RMS and peak transients differently (as the ear does) for more loudness
  with more clarity. (Prominent in the L3-LL low-latency variant.)
- **Look-ahead** for overshoot-free brickwall limiting.

Sources:
- Waves — L3 Multimaximizer: https://www.waves.com/plugins/l3-multimaximizer
- Waves — L3-LL Multimaximizer (ARC / low latency): https://www.waves.com/plugins/l3-ll-multimaximizer
- Mix — Field Test: Waves L3 Multiband Peak Limiter/Maximizer: https://www.mixonline.com/technology/field-test-waves-l3-multiband-peak-limiter-maximizer-370248

## What CUE RACK implements (`Source/DSP/ApiLimiter.h`)

A faithful-in-spirit emulation that stays real-time and header-only:

1. **Drive + colour.** Input gain (the GAIN knob) pushes a subtle 2520 /
   transformer `IronStage` stage, keeping the CUE "API" flavour on the way in.
2. **4-band split** using `juce::dsp::LinkwitzRileyFilter` (LR4) crossovers at
   **110 / 750 / 4500 Hz**, with **allpass phase compensation** on the
   lower bands so all four bands **sum flat** (validated to 0.00 dB across the
   spectrum in the standalone reconstruction test). The real L3 uses
   *linear-phase* crossovers; we trade a little phase for zero added filter
   latency and CPU. A future "HQ" mode could swap in FFT linear-phase splits.
3. **Per-band look-ahead brickwalls** (2 ms), each with a monotonic-queue
   sliding-maximum detector and a dual-stage / ARC release. Because each band
   is limited on its own, bands don't cross-pump.
4. **Auto Release (ARC).** When `AUTO` is on, the release is program-dependent:
   it recovers quickly right after a transient and eases toward a slower
   release for sustained material, reducing pumping while keeping loudness.
5. **Final true-peak-aware brickwall** (1.5 ms) on the summed signal guarantees
   the output never exceeds the ceiling. With `TP` (true peak) on, the final
   stage aims ~0.6 dB below the set ceiling so inter-sample peaks stay under it
   (a pragmatic ISP approximation without oversampling).

Reported latency is constant (`bandLookahead + finalLookahead`); when the
module is bypassed the signal is routed through a matched delay so the host's
plugin-delay compensation never changes.

## Controls

`GAIN` (drive) · `CEILING` (output ceiling) · `RELEASE` (base release) ·
`AUTO` (ARC auto-release) · `TP` (true-peak ceiling). The panel shows live
per-band gain reduction (LO / LM / HM / HI).

## Verification

`ApiLimiter`'s core was validated with a standalone C++ harness
(`no JUCE required`):
- the sliding-maximum queue matches a brute-force windowed max;
- the brickwall never lets output exceed the ceiling and reports sane GR;
- the 4-band allpass-compensated Linkwitz-Riley split reconstructs the input
  flat to within **0.00 dB** from 50 Hz to 15 kHz (no comb filtering).
