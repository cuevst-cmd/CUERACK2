# CUERACK — Master Panel Audit

Scope: `Source/DSP/MeterProbe.h`, `Source/UI/Modules/MasterPanel.h`, and the master
gain staging in `Source/PluginProcessor.cpp`.

**Build status: not compiled.** The sandbox Linux VM was unavailable this session
(`VM_DISK_SPACE_INSUFFICIENT`), so every finding below is from static analysis and
hand-derivation. A verification harness is included — build and run it before
trusting any of this.

---

## 1. What was already correct

The BS.1770 implementation is, structurally, right. Worth stating plainly because
most of the changes below are around the edges of a sound core.

| Element | Verdict |
|---|---|
| K-weighting stage order (shelf → high-pass) | Correct per BS.1770-5 |
| Coefficient parameterisation | Matches the published De Man/Reiss derivation, including the exact constants `1681.974450955533`, `0.4996667741545416`, `38.13547087602444`, `0.5003270373238773` |
| Filters designed at the running sample rate | Correct — avoids the common 48 kHz-only hardcode |
| Channel summing | `z_L + z_R` with G=1.0 each, **summed not averaged** — correct |
| The `-0.691` offset | Correct, and exactly cancels K-weighting gain at 1 kHz |
| Momentary / short-term windows | 40 × 10 ms = 400 ms, 300 × 10 ms = 3 s — exact at 44.1/48/88.2/96/192 kHz |
| Integrated blocking | 400 ms blocks on a 100 ms hop (75% overlap) — correct |
| Absolute gate −70 LUFS, relative gate −10 LU | Correct per BS.1770-4/-5 |
| Histogram stores exact block energy, not bin centres | Good — only the gate boundary quantises |
| Meter tap point | Post-limiter, post-output-trim — correct, this is the delivered signal |

One caveat I could **not** discharge without a compiler: I verified the coefficient
formulas are the standard published ones, but I did not numerically confirm they
reproduce the BS.1770 Table 1 values at 48 kHz. `testSineCalibration` in the new
harness does exactly that.

---

## 2. Issues found and fixed

### 2.1 Peak-hold republished consumed values — `MeterProbe::process`

```cpp
float pkL = peakL.load (relaxed);      // reads 0.5
pkL = jmax (pkL, |sample|);            // -> 0.6
                                       // UI: exchange(0) consumes and displays 0.5
peakL.store (pkL, relaxed);            // stores 0.6, which still contains that 0.5
```

Load-modify-store is not atomic against the UI thread's `exchange(0)`. A peak the
UI had already consumed got written back and shown again on the next tick, so the
bar and the peak-hold read high and decayed more slowly than the ballistics
intended.

**Fixed** with a block-local max published through a compare-exchange loop — the
same pattern already used for `outputLevel` in `PluginProcessor::processBlock`,
so this was an inconsistency rather than a design choice.

### 2.2 RST wiped the live meters and kicked the filters — `resetMeasurementState`

`RST` → `resetLoudnessMeasurement()` → `requestMeasurementReset()` → a *full* reset
that cleared the energy ring, momentary, short-term, correlation **and the
K-weighting biquad state**.

Two problems. Blanking M and S on an integrated reset is not what any mastering
meter does. Worse, zeroing the biquad histories mid-signal injects a filter
transient into the very next momentary reading.

**Fixed** by splitting the reset into two scopes:

- `requestLoudnessReset()` — integrated + true-peak hold only. What RST now calls.
- `requestFullReset()` — everything including filter state. For transport
  discontinuities.

`chunksSinceReset` is zeroed on the loudness reset, so the first post-RST
integrated block is composed purely of post-RST audio. No contamination.

### 2.3 Correlation ballistics depended on the host buffer size

```cpp
corrSmooth = 0.85f * corrSmooth + 0.15f * instantaneous;   // per block
```

A fixed per-block coefficient makes the time constant a function of the DAW's
buffer setting: τ ≈ 8 ms at 64 samples, ≈ 131 ms at 1024 — a 16× spread for the
same audio. The bar behaved differently depending on an unrelated preference.

Second defect: on silence `denom` fell below the guard and the meter **froze** on
whatever the last audible block read, rather than returning to neutral.

**Fixed.** The coefficient is now derived from block duration against a fixed
300 ms time constant, and silence eases the reading back toward +1.

### 2.4 True-peak oversampling could overrun

```cpp
if (truePeakOversampling == nullptr || nCh != preparedChannels) return;
const juce::dsp::AudioBlock<const float> inputBlock (buffer);   // ALL channels
```

`nCh` is `jmin (2, buffer.getNumChannels())`, so a 4-channel buffer against a
2-channel oversampler passes the guard — then the block wraps all 4 channels and
`processSamplesUp` walks past its allocation. There was also no guard against a
block longer than `initProcessing`'s prepared size.

The declared bus layout is mono/mono or stereo/stereo, so this is defensive rather
than a live crash. But the guard was checking the wrong quantity.

**Fixed**: the block is built from exactly `preparedChannels` pointers, and
oversized blocks skip true-peak measurement rather than overrunning.

Also changed: the oversampling factor is now 4× at ≤48 kHz and 2× above. BS.1770-4
Annex 2 wants an effective rate ≥192 kHz; 4× was being paid at 96 kHz where 2×
already clears the bar.

### 2.5 Momentary and short-term published invalid windows

`windowLufs` normalises over `jmin (chunks, ringFilled)`. Before the window filled,
it returned a correctly-normalised average of *fewer* chunks — a plausible-looking
number that is not the specified measurement. Short-term in particular showed a
confident value for the first 3 seconds of every session.

**Fixed**: both publish `-100` until their window is full, which the existing
`--.-` render path already handles. Per EBU R128.

### 2.6 Measured true peak was computed every block and thrown away

`MasterMeters::truePeakMaxDbtp` was populated by the oversampling path — the most
expensive thing in the probe — and never read by `MasterPanel`. The panel ran a 4×
FIR half-band filter over every block to display nothing.

For a mastering meter aimed at streaming delivery this is the number that decides
whether the master survives lossy encoding. **Fixed** — see §3.

### 2.7 The LUFS values were clipping their column

At the default 1180×900 editor size, MASTER lands ~177 px wide, giving the
right-hand readout column about **69 px**. The existing code drew a 26 px label
plus `"-14.2 LUFS"` at 13 pt monospace (~78 px) into the remaining ~43 px, with
`useEllipses = false`. The unit was being silently clipped off.

**Fixed** by dropping the glued-on unit — the row label carries it, and a single
dim `LUFS` caption sits in the header strip. Values are right-aligned at 12 pt.

### 2.8 Dead branch in the peak bar fill

The third `fillRect` in `drawBar` re-filled the whole bar whenever the signal sat
below −3 dBFS, and the second produced a zero-height rectangle in that case.
Harmless, but it obscured the intent. Rewritten as an explicit two-zone fill.

---

## 3. Streaming loudness targets — now in the panel

### The numbers

| Platform | Integrated target | True-peak ceiling | Behaviour |
|---|---|---|---|
| **Spotify** | **−14 LUFS** | **−1 dBTP** | Normalisation on by default. Louder masters are turned **down**; quieter ones are turned up only if "Normalize volume" is on. Playback modes: Loud −11, Normal −14, Quiet −19. |
| **Apple Music** | **−16 LUFS** | **−1 dBTP** | Sound Check. Louder masters are turned down; quieter ones are **not** boosted, so −16 acts as a ceiling rather than a match. Apple Digital Masters also wants 24-bit delivery. |

For context, the −14 LUFS figure is shared by YouTube, TIDAL, Amazon Music and
SoundCloud. Apple is the deliberate outlier at −16.

### Why −1 dBTP on both

Lossy codecs (AAC, Ogg Vorbis) don't preserve sample values. The decoder
reconstructs a continuous waveform that can peak *above* the highest sample it was
encoded from. A master sitting at 0.0 dBFS clips on playback even though the
delivered file never does. −1 dBTP buys back that margin. This is why the panel now
shows dBTP rather than only sample peak — §2.6.

### How it's surfaced

The right-hand column now reads **M / S / INT / TP**, with:

- **INT colour-coded** — teal inside the −16…−14 delivery window, ember above
  −13.5 (both platforms will turn it down), dim below −16.5.
- **TP colour-coded** — ember above −1 dBTP, sand within 1 dB of it, cream below.
- A **delivery ruler** spanning −20…−10 LUFS with coloured ticks at both targets,
  the band between them shaded, and a marker showing where integrated currently
  sits.
- Two legend lines, **`APPLE  +2.6`** / **`SPOTIFY  +0.6`**, giving the exact
  offset each platform would apply. Positive means it gets turned down by that
  much.

The ruler block is skipped if the panel is resized too short to clear the readout
rows, so it degrades rather than overlapping.

### One judgement call worth your disagreement

I coloured "above −14" as ember. That reads as an error state, and it isn't one —
plenty of records are deliberately mastered louder and simply accept the turn-down.
What you actually lose by going louder is dynamic range, not compliance. If you'd
rather the ember be reserved for the −1 dBTP overshoot (which *is* an unambiguous
defect) and have INT stay neutral, that's a one-line change in `integratedColour`.

---

## 4. Not changed, but you should know

**Mono instances read 3.01 LU below stereo.** BS.1770 defines mono as a single
channel at weight 1.0, so the same programme measured mono vs. dual-mono stereo
differs by exactly 3.01 LU. Both readings are correct for the material they
describe. The new `testChannelSumming` pins this so it can't silently drift, but
if you ever run a mono instance alongside a stereo one, expect the gap.

**The probe keeps running with the editor closed.** `MeterProbe::process` always
accumulates, but nothing consumes `peakL/peakR` until a UI exists. The first read
after opening the editor returns a peak accumulated over the whole closed period.
Cosmetic, one frame.

**`computeIntegrated()` runs on the audio thread**, sweeping 1600 histogram entries
up to every 100 ms. It's bounded and allocation-free so it's real-time legal, but
it is the largest single spike in the probe. Worth knowing if you ever chase
worst-case block time.

**`prepareToPlay` doesn't guard against the host exceeding `samplesPerBlock`.**
The probe now survives it; the rest of the rack was not audited for this.

---

## 5. Verifying it

`Source/DSP/tests/MeterTests.cpp` — new, follows the existing `DynamicsTests.cpp`
conventions and is not part of the plugin build.

```
g++ -O1 -std=c++17 -I <JUCE>/modules -I <repo>/Source \
    -DJUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1 -DJUCE_STANDALONE_APPLICATION=1 \
    MeterTests.cpp juce_core.o juce_events.o juce_audio_basics.o juce_dsp.o \
    -pthread -o metertests && ./metertests
```

Runs at 44.1, 48 and 96 kHz:

| Test | Checks |
|---|---|
| `testSineCalibration` | EBU Tech 3341 case 1/2 — a 1 kHz sine at −23 and −33 dBFS must read exactly −23.0 and −33.0 LUFS on M, S and I. **This is the one that catches a bad coefficient.** |
| `testChannelSumming` | dual-mono reads +3.01 LU above single-channel |
| `testAbsoluteGate` | silence padding excluded from integrated |
| `testRelativeGate` | a −43 dBFS section is dropped; 20 s at −23 + 20 s at −43 gives −23, not the −25.97 an ungated mean would |
| `testWindowValidity` | M invalid before 400 ms, S before 3 s |
| `testLoudnessResetScope` | RST clears I and TP, leaves M running, and I re-converges on post-RST material only |
| `testCorrelationIsBlockSizeInvariant` | identical settling at 64 and 1024 samples |
| `testCorrelationRecoversFromSilence` | returns to neutral instead of freezing |
| `testPeakConsumption` | a consumed peak is not republished |
| `testTruePeakSeesInterSamplePeaks` | fs/4 sine at 45° — sample peak −3.01 dBFS, true peak 0 dBTP |
| `testOversizedBlockIsSafe` | a block larger than the prepared size doesn't corrupt state |

If `testSineCalibration` passes at all three rates, the K-weighting, the channel
summing and the mean-square arithmetic are all correct, and §1's outstanding
caveat is discharged.

---

## 6. Files touched

| File | Change |
|---|---|
| `Source/DSP/MeterProbe.h` | Rewritten — §2.1–2.5 |
| `Source/UI/Modules/MasterPanel.h` | Rewritten — §2.6–2.8, §3 |
| `Source/PluginProcessor.h` | `resetLoudnessMeasurement()` now calls `requestLoudnessReset()` |
| `Source/DSP/tests/MeterTests.cpp` | New |

`PluginProcessor.cpp` unchanged — the gain staging and meter tap point were
already correct.

---

## Sources

- [Spotify / Apple loudness targets and true-peak ceilings — Mat Leffler-Schulman Mastering](https://matlefflerschulman.com/mastering-articles/loudness-targets-and-mastering-for-streaming-platforms)
- [LUFS targets per platform 2026 — Forasoft](https://www.forasoft.com/learn/audio-for-video/articles-audio/lufs-targets-per-platform-2026)
- [Why Apple chose −16 LUFS for Apple Music — Production Expert](https://www.production-expert.com/production-expert-1/apple-choose-16lufs-loudness-level-for-apple-music-heres-why)
- [Apple Music loudness, Sound Check and Apple Digital Masters — Critical Listening Lab](https://www.criticallisteninglab.com/en/learn/loudness/apple-music)
- [Mastering for Spotify & Apple Music: LUFS, true peak & file specs — Artistrack](https://artistrack.com/mastering-spotify-apple-music-lufs-true-peak/)
