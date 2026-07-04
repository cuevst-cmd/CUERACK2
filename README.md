# CUE RACK

Rack-style multi-effects plugin (AU / VST3 / Standalone) with a GPU-rendered
"CUE ORB" visualizer that fingerprints the current settings and reacts to
edits and audio.

Signal chain: `IN > EQ > COMP > CRUSH > DELAY > REVERB > IMAGER > LIMITER > OUT`

The dynamics modules emulate API hardware behavior (2500-style compressor
with Thrust and FF/FB modes, 550B-style proportional-Q EQ, shared 2520 +
transformer "IronStage" saturation) — see `docs/API_SOUND_RESEARCH.md`.
DSP lives in `Source/DSP/`.

## Building (CLion, macOS)

1. JUCE is referenced from `/Users/jerryvolpe/Documents/JUCE` (see
   `CUERACK_JUCE_PATH` in CMakeLists.txt). Requires a recent JUCE (8.x).
2. First build after this restructure: **Tools > CMake > Reset Cache and
   Reload Project** (the old cache still references the template project).
3. Build the `CUERACK_Standalone` target and run it to see the UI, or
   `CUERACK_AU` / `CUERACK_VST3` for a DAW (`COPY_PLUGIN_AFTER_BUILD` is on,
   so plugins install to `~/Library/Audio/Plug-Ins` automatically).

## Layout

```
Source/
  PluginProcessor.*        audio processor + APVTS
  PluginEditor.*           rack layout, scaling, patch-cable overlay
  Parameters.h             every parameter ID + layout (single source of truth)
  UI/
    CueLookAndFeel.*       charcoal/cream visual language
    ModulePanel.*          base panel: plate, screws, power switch, control factories
    Modules/*.h            the 8 panels (7 FX + master)
```

## UI notes

- Fixed 1180x840 design canvas, uniformly scaled; window resizes at a locked
  aspect ratio (75%–200%).
- Stepped knobs (EQ frequencies, comp ratio/attack/knee/thrust) mirror the API
  hardware switches. Drag any knob to see its value in a popup.
- Patch cables are decorative (accent colours: orange/blue/green/purple).
