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

Builds are **universal** (Intel `x86_64` + Apple Silicon `arm64`) by default.
For faster single-arch iteration during development, configure with
`-DCUERACK_UNIVERSAL=OFF` (builds for your Mac's native architecture only).
Release builds should stay universal; `build_pkg.sh` verifies both slices are
present with `lipo` before signing.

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

## Releasing updates

The version lives in **one place**: `project(CUERACK VERSION x.y.z)` in
`CMakeLists.txt`. It flows to the compiled binary (`CUERACK_VERSION`), the
installer filename/version (`build_pkg.sh`), and the release tag.

To ship an update:

1. Bump `project(CUERACK VERSION ...)` in `CMakeLists.txt`, commit, and push.
2. Run `./release.sh`. It builds Release, signs + notarizes the installer,
   tags `vX.Y.Z`, pushes the tag, and creates a GitHub Release with
   `CUERACK-X.Y.Z.pkg` attached.

Requires the GitHub CLI (`brew install gh && gh auth login`) plus the signing
certs / notary profile that `build_pkg.sh` already expects.

## In-app updater

The header's **v0.1.0 button** (top-right) checks GitHub for a newer release.
`Source/UI/UpdateChecker.*` calls
`api.github.com/repos/cuevst-cmd/CUERACK2/releases/latest`, compares the tag to
the running build, and — if newer — offers to open the installer download.
Nothing installs automatically; the user is sent to the signed `.pkg`. The repo
owner/name are set via `CUERACK_GH_OWNER` / `CUERACK_GH_REPO` in `CMakeLists.txt`.
