# CUE Dual-Topology Bus Compressor

## Product intent

The compressor combines two intentionally different bus-compression models:
an RMS VCA path for controlled, punchy action and a peak-sensitive optical path
for program-dependent recovery. Threshold, Ratio, Attack, Release, Makeup,
Knee, sidechain Thrust, Type and parallel Mix retain their original parameter
IDs, ranges, defaults and choice orders so saved projects and host automation
stay mechanically compatible. Type index 0 is now labelled `API VCA`; index 1
is `OPTO T4`.

## Signal path

`input -> LF transformer emphasis -> linked VCA and optical detectors -> selected/morphed gain`

`makeup/gain -> supply sag -> voltage valve -> push-pull output valve -> transformer de-emphasis -> bounded analogue rail -> ultrasonic low-pass -> DC blocker -> parallel mix`

- The larger of the left/right detector values controls one gain coefficient,
  preserving the stereo image under asymmetric input.
- API VCA uses a 5 ms RMS detector and a single attack/release envelope.
- OPTO T4 uses a peak detector, calibrated to the RMS curve for steady sine
  ratio consistency, and a dual-memory optical envelope.
- Both detector/envelope branches stay warm and Type changes morph over 30 ms,
  avoiding stale state and mode-switch clicks.
- Hard, medium and soft knees and the three sidechain tilt modes retain their
  existing behavior.

## Optical timing model

Gain reduction is held internally as positive double-precision dB. In OPTO T4,
a fast branch follows the selected attack/release values. A second branch
charges more slowly and releases around 3.4 times slower, with additional depth
dependence. The larger branch drives the optical cell:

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
more strongly while remaining close to flat at small signal. The VCA model uses
subtle stage colour and sag; the optical model uses stronger tube colour and a
deeper shared sag response. These amounts morph with Type. The DC blocker and
ultrasonic filter derive their coefficients from sample rate. A gentle
slope-normalised analogue rail is effectively inactive at normal level but
bounds pathological gain settings if the rack limiter is placed before the
compressor.

## Real-time contract

- No allocation, locks, file access or blocking work occurs in `process()`.
- Filter and nonlinear state is fixed-size and prepared/reset outside the
  sample loop.
- Makeup and Mix change over 30 ms; Threshold, Ratio and Knee over 10 ms;
  Thrust over 20 ms; and Type over 30 ms after first saved-state synchronisation.
- Power bypass is a 15 ms click-free crossfade. Detector, optical, valve and
  transformer states keep running while bypassed, so re-entry cannot resume
  stale audio history.
- The audio thread publishes only one relaxed atomic gain-reduction value; VU
  spring/damping animation lives entirely on the message thread.

## Manual validation

After building in CLion, check at 44.1, 48, 96 and 192 kHz:

- mono and stereo silence remain finite and free of DC buildup;
- a hot left channel produces the same gain change on a quiet right channel;
- OPTO T4 sustained compression releases more slowly than a short transient
  and more slowly than API VCA;
- changing Type, Threshold, Ratio, Knee or Thrust while audio runs does not
  produce a block-boundary click;
- Mix at 0% nulls against the untouched input after its short smoothing ramp;
- nominal signals remain close to unity below threshold while hot makeup gains
  thicken progressively without numerical runaway;
- the analog VU returns smoothly to 0 dB and does not move the audio-thread
  detector state.
