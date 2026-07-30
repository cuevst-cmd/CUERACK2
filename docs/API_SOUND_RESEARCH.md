# The "API Sound" — Research Notes for CUE RACK

Reference for the DSP implementation phase. The UI being built now already exposes the parameters these findings call for, so the DSP drops in behind the existing knobs.

> Compressor note: these 2500 notes describe the original/legacy model. The
> current compressor keeps those automation IDs and useful sidechain options,
> but Type now selects the two models detailed in `OPTO_TUBE_COMPRESSOR.md`:
> API VCA at the existing index 0 and OPTO T4 at index 1. The API research still
> applies to the EQ, limiter and shared IronStage users.

## What makes the API sound

Every API unit runs the signal through the same all-discrete building blocks: the 2520 discrete op-amp and custom input/output transformers. The result is described consistently as forward aggressive mids, solid tight lows, and a subtle harmonic thickening that scales with level ("punch"). An emulation therefore has two halves: a clean core algorithm (compression curve, EQ curve) plus a shared "iron" output-stage coloration block. UAD's own API emulations advertise exactly this: modeling the discrete circuit path, the custom transformers, the 2510/2520 op-amps, band interactions, and clip points.

## The 2520 op-amp

High slew rate and high headroom — transients pass intact until the stage is pushed, then it clips fairly abruptly and musically (mostly odd harmonics). DSP approach: a soft-clip waveshaper (tanh or odd polynomial) that stays nearly linear at nominal level and engages only near the top of the range. Keep it subtle by default; expose drive internally per module.

## The transformers

Core saturation is frequency-dependent: the lower the frequency, the earlier the core saturates, so lows generate harmonics (mostly 3rd, some even-order from asymmetry) and, when the core is saturated by a big low note, the highs riding on it distort too (intermodulation). There is also mild hysteresis.

DSP approach (standard technique from the KVR/Variety-of-Sound literature):

1. Pre-emphasize lows (low shelf boost) into the nonlinearity so LF saturates first
2. Waveshape with a polynomial containing both even and odd terms
3. De-emphasize (inverse shelf) after
4. Run the waveshaper oversampled 2–4x and filter before downsampling to kill aliasing
5. Optional: simple state-based hysteresis for the last few percent of realism

Plan: build this once as a reusable `IronStage` DSP block (2520 clip + transformer LF saturation, oversampled) and place it at the output of the dynamics modules.

## Round 2 findings (UAD/Waves deep-dive) — legacy compressor model

From the UAD and Waves 2500 documentation: Thrust is a patented sidechain
filter with a **10 dB/decade rising tilt** (the exact inverse of the pink
noise energy curve) placed at the input of an **RMS detector** — and the
2500 always uses **per-channel RMS detectors**. "OLD" is specifically
**feedback topology with peak detection** (API 525 heritage); "NEW" is
feed-forward RMS. The hardware ratio ladder ends at **infinity:1**. Knees:
HARD = immediate ratio, MED = slight fade-in, SOFT = "over-easy" gradual
approach.

This detector/control contract informed the first `ApiCompressor`. The current
dual-topology model retains the ratio, attack, knee and Thrust control contract,
while replacing NEW/OLD with distinct VCA/RMS and optical/peak branches (the
tilt sections remain normalised at 1 kHz so threshold calibration holds).
`ApiLimiter` is a 2 ms
lookahead brickwall (sliding-window maximum + smoothed envelope + true
ceiling clamp, constant reported latency). Verified numerically by
`Source/DSP/tests/DynamicsTests.cpp` — ratio accuracy, LIM mode, unity below
threshold, VCA/Opto calibration, Thrust bass rejection and 1 kHz calibration,
brickwall ceiling, latency, and transparency all pass.

Sources: [UAD API 2500 manual](https://help.uaudio.com/hc/en-us/articles/4419505673620-API-2500-Bus-Compressor-Manual),
[Waves API 2500 manual (PDF)](https://www.waves.com/1lib/pdf/plugins/api-2500.pdf),
[API 2500 hardware manual (PDF)](https://apiaudio.com/docs/manuals/2500_user_18-06-18.pdf),
[Rudrich look-ahead limiter notes](https://github.com/DanielRudrich/SimpleCompressor/blob/master/docs/lookAheadLimiter.md),
[Signalsmith: designing a limiter](https://signalsmith-audio.co.uk/writing/2022/limiter/)

## API 2500 — the compressor blueprint

The parameters on our Compressor panel map 1:1 to the 2500:

- **Thrust®**: a sidechain-only tilt filter that attenuates LF energy and lifts HF in the detector, so bass doesn't dominate detection. Less pumping, low-end transients punch through. Three positions: NORM (off), MED, LOUD. Implement as a first-order tilt/high-pass in the sidechain only.
- **NEW vs OLD**: NEW = feed-forward (detector reads the input) — aggressive, precise. OLD = feedback (detector reads the compressed output) — smoother, vintage, more forgiving. Implement feedback mode by feeding the previous gain-reduced sample/block into the detector.
- **Knee**: HARD / MED / SOFT — interpolated knee width around threshold.
- **Stepped attack (0.03–30 ms) and ratio (1.5:1–10:1)** switches, like the hardware. Slower attack = punchier (transient escapes before clamping).
- Variable release, makeup gain, then the 2520 + transformer output stage.

## API 550A / 550B / 560 — the EQ blueprint

- **Proportional Q**: bandwidth narrows as |gain| increases — broad and musical at ±2 dB, surgical at ±12 dB. Implement as Q(g) = Q0 + k·|gain|, recomputing filter coefficients when gain changes.
- **Reciprocal curves**: a cut exactly mirrors a boost (undoing a boost with an equal cut returns to flat). RBJ-style peaking filters with matched Q satisfy this natively.
- **Stepped controls**: 7 selectable frequencies per band, gain in steps to ±12 dB. The 550B is the 4-band version (LF 30–400, LMF 75–1k, HMF 800–6.5k, HF 2.5k–20k), LF/HF switchable peak/shelf. Our EQ panel follows the 550B.
- The rest of the character (band interaction, clip points) comes from the shared 2520/transformer stage.

## Mapping to CUE RACK modules

- **Compressor** = CUE dual VCA/optical model with Thrust, knee, stepped
  attack/ratio, gain and mix automation contract
- **Limiter** = fast feed-forward peak limiter + 2520-style clip stage (API-flavored, not a specific unit)
- **EQ** = 550B-style 4-band proportional-Q, stepped frequencies, ±12 dB, LF/HF shelf switches
- **Reverb / Delay / Crusher / Imager** = clean digital; optionally run the IronStage lightly on their outputs for glue
- **IronStage** = shared oversampled saturation block (2520 clip + transformer LF sat), built once

## Sources

- [UAD API 2500 Bus Compressor](https://www.uaudio.com/products/api-2500-bus-compressor) and [manual](https://help.uaudio.com/hc/en-us/articles/4419505673620-API-2500-Bus-Compressor-Manual)
- [API 2500+ product page](https://apiaudio.com/product/2500-stereo-bus-compressor/)
- [Recording Magazine API 2500 review](https://www.recordingmag.com/resources/featured-reviews/universal-audio-api-2500-bus-compressor/)
- [API 550A product page](https://apiaudio.com/product/550a-discrete-3-band-eq/)
- [API 550B manual (PDF)](https://barryrudolph.com/recall/manuals/api550b.pdf)
- [Waves: API 550 vs 560 explained](https://www.waves.com/api-550-or-api-560-the-differences-explained)
- [UAD API 500 Series EQ Collection](https://www.uaudio.com/products/api-500-series-eq-collection) and [manual](https://help.uaudio.com/hc/en-us/articles/32524771071636-API-500-Series-EQ-Collection-Manual)
- [KVR DSP forum: transformer modelling](https://www.kvraudio.com/forum/viewtopic.php?t=461007)
- [Variety of Sound: audio transformer modeling](https://varietyofsound.wordpress.com/2023/10/25/an-update-on-audio-transformer-modeling/)
- [Sound On Sound: API 312](https://www.soundonsound.com/reviews/api-312)
