# CUE Optical / Tube Compressor

## Product intent

The compressor takes its control hierarchy and broad two-row proportions from
classic optical tube hardware without copying another manufacturer's branding.
Its five primary controls are Gain, Ratio, Threshold, Attack and Release. The
rack's established Knee, sidechain Tilt, FF/FB topology and parallel Mix remain
present, with their original parameter IDs, types, ranges, defaults and choice
orders so saved projects and host automation stay mechanically compatible.
Because the DSP model itself changed, old sessions intentionally acquire the
new optical timing and tube colour; this is automation compatibility, not
bit-identical legacy sonic recall.

## Signal path

`input -> LF transformer emphasis -> linked detector -> optical gain`

`makeup/gain -> supply sag -> voltage valve -> push-pull output valve -> transformer de-emphasis -> bounded analogue rail -> ultrasonic low-pass -> DC blocker -> parallel mix`

- The larger of the left/right detector values controls one gain coefficient,
  preserving the stereo image under asymmetric input.
- Feed-forward mode uses a 5 ms RMS detector. Feedback mode reads the signal
  through the previous optical gain and uses peak detection with a calibrated
  reconstruction of the static curve, avoiding fast-attack overshoot while
  keeping the selected steady-state ratio.
- Hard, medium and soft knees and the three sidechain tilt modes retain their
  existing behavior.

## Optical timing model

Gain reduction is held internally as positive double-precision dB. A fast
branch follows the selected attack/release values. A second branch charges more
slowly and releases around 3.4 times slower, with additional depth dependence.
The larger branch drives the cell:

- brief peaks mainly charge the fast branch and recover quickly;
- sustained material charges the memory branch and develops a long optical
  tail;
- both branches converge to the same static curve, so steady-state ratio and
  threshold calibration do not drift.

The stronger the requested reduction, the slightly faster the optical attack,
approximating the light-dependent response of a physical cell.

## Tube and transformer model

The former compressor-specific API IronStage has been removed. Input and output
valve stages use slope-normalised asymmetrical rational transfer curves. The
nonlinear residual is processed with first-order antiderivative antialiasing
(ADAA), leaving the small-signal path direct. This has three practical benefits:

1. nonlinear harmonics are substantially less aliased than a raw base-rate
   waveshaper;
2. the compressor adds no oversampling latency;
3. parallel Mix has no extra oversampling delay; only the intended analogue
   filter phase remains on the wet path.

A +2.2 dB / -2.2 dB shelf pair makes low frequencies drive the nonlinear path
more strongly while remaining close to flat at small signal. Slow shared sag
keeps stereo color stable. The DC blocker and ultrasonic filter derive their
coefficients from sample rate. A gentle slope-normalised analogue rail is
effectively inactive at normal level but bounds pathological gain settings if
the rack limiter is placed before the compressor.

## Real-time contract

- No allocation, locks, file access or blocking work occurs in `process()`.
- Filter and nonlinear state is fixed-size and prepared/reset outside the
  sample loop.
- Makeup and Mix changes are smoothed over 30 ms after their first saved-state
  synchronisation.
- Power bypass is a 15 ms click-free crossfade. Detector, optical, valve and
  transformer states keep running while bypassed, so re-entry cannot resume
  stale audio history.
- The audio thread publishes only one relaxed atomic gain-reduction value; VU
  spring/damping animation lives entirely on the message thread.

## Manual validation

After building in CLion, check at 44.1, 48, 96 and 192 kHz:

- mono and stereo silence remain finite and free of DC buildup;
- a hot left channel produces the same gain change on a quiet right channel;
- sustained compression releases more slowly than a short transient;
- Mix at 0% nulls against the untouched input after its short smoothing ramp;
- nominal signals remain close to unity below threshold while hot makeup gains
  thicken progressively without numerical runaway;
- the analog VU returns smoothly to 0 dB and does not move the audio-thread
  detector state.
