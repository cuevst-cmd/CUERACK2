# CUE RACK

Rack-style multi-effects plugin (AU / VST3 / Standalone) with a GPU-rendered
"CUE ORB" visualizer that fingerprints the current settings and reacts to
edits and audio.

Signal chain: `IN > EQ > COMP > CRUSH > DELAY > REVERB > IMAGER > LIMITER > OUT`

The dynamics modules emulate API hardware behavior (2500-style compressor
with Thrust and FF/FB modes, 550B-style proportional-Q EQ, shared 2520 +
transformer "IronStage" saturation) — see `docs/API_SOUND_RESEARCH.md`.
DSP lives in `Source/DSP/`.

## Building

Requires a recent JUCE (8.x) and CMake 3.22+. The build is cross-platform:
macOS produces **AU + VST3 + Standalone**, Windows produces **VST3 +
Standalone** (AU is macOS-only).

### JUCE location

CMake looks for a local JUCE clone via `CUERACK_JUCE_PATH`. The default is
per-OS (`C:/JUCE` on Windows, `/Users/jerryvolpe/Documents/JUCE` on macOS,
`~/JUCE` on Linux). Override it however is convenient:

- CMake flag: `-DCUERACK_JUCE_PATH=/path/to/JUCE`
- Environment variable: `CUERACK_JUCE_PATH` (takes precedence over the default)
- CLion: Settings > Build > CMake > CMake options

### macOS (CLion)

1. First build after a restructure: **Tools > CMake > Reset Cache and Reload
   Project** (an old cache can still reference the template project).
2. Build `CUERACK_Standalone` to see the UI, or `CUERACK_AU` / `CUERACK_VST3`
   for a DAW. `COPY_PLUGIN_AFTER_BUILD` installs plugins to
   `~/Library/Audio/Plug-Ins` automatically.

### Windows (Visual Studio / CLion)

1. Install Visual Studio 2022 (Desktop C++ workload) and CMake. Point
   `CUERACK_JUCE_PATH` at your JUCE clone (default `C:\JUCE`).
2. Configure and build from a Developer PowerShell:

   ```powershell
   cmake -B cmake-build-release -DCMAKE_BUILD_TYPE=Release
   cmake --build cmake-build-release --config Release --target CUERACK_All
   ```

   Or open the folder in Visual Studio / CLion and build the `CUERACK_All`
   (or individual `CUERACK_Standalone` / `CUERACK_VST3`) target.
3. `COPY_PLUGIN_AFTER_BUILD` installs the VST3 to your user VST3 folder. Most
   DAWs also scan `C:\Program Files\Common Files\VST3` — the installer (below)
   puts it there for all users.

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
2. Cut the release on each platform:
   - **macOS:** run `./release.sh`. It builds Release, signs + notarizes the
     installer, tags `vX.Y.Z`, pushes the tag, and creates a GitHub Release
     with `CUERACK-X.Y.Z.pkg` attached.
   - **Windows:** run `pwsh ./release.ps1`. It builds Release, compiles the
     Inno Setup installer, and uploads `CUERACK-X.Y.Z-Windows.exe`. If the
     tag/release already exists (e.g. macOS ran first) it attaches the
     Windows installer to the same release instead of failing, so both
     installers live under one `vX.Y.Z` tag.

macOS releasing requires the GitHub CLI (`brew install gh && gh auth login`)
plus the signing certs / notary profile that `build_pkg.sh` expects. Windows
releasing requires the GitHub CLI (`winget install GitHub.cli`) and
[Inno Setup 6](https://jrsoftware.org/isdl.php); see `build_installer.ps1` to
build just the installer from existing binaries.

### Windows installer

`installer/CUERACK.iss` (Inno Setup) installs the VST3 to
`C:\Program Files\Common Files\VST3` and the Standalone app under
`Program Files`. Build it standalone with:

```powershell
pwsh ./build_installer.ps1
```

The version is read from `CMakeLists.txt`, so it stays in lockstep with the
binary and the release tag. The installer is unsigned by default — sign the
resulting `.exe` with `signtool` if you have a code-signing certificate.

## In-app updater

The header's **v0.1.0 button** (top-right) checks GitHub for a newer release.
`Source/UI/UpdateChecker.*` calls
`api.github.com/repos/cuevst-cmd/CUERACK2/releases/latest`, compares the tag to
the running build, and — if newer — offers to open the installer download. It
picks the release asset that matches the running OS (`.pkg` on macOS,
`.exe`/`.msi` on Windows), so a single release can carry both installers.
Nothing installs automatically; the user is sent to the download. The repo
owner/name are set via `CUERACK_GH_OWNER` / `CUERACK_GH_REPO` in `CMakeLists.txt`.
