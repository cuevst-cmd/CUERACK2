# CUE RACK

Rack-style multi-effects plugin (AU / VST3 / Standalone) with a GPU-rendered
"CUE ORB" visualizer that fingerprints the current settings and reacts to
edits and audio.

Signal chain: `IN > DRAG-ORDERED AUDIO MODULES > OUT`. Moving a panel changes
the audible serial order using a lock-free, fixed-size route snapshot.

The compressor is a CUE optical/tube design with stereo-linked,
program-dependent gain reduction and an antialiased valve/transformer wet
path; its legacy Thrust, knee and FF/FB controls remain automation-compatible
— see `docs/OPTO_TUBE_COMPRESSOR.md`. The EQ retains its API-inspired
proportional-Q curves and the LIMITER is a multiband maximizer in the spirit
of the Waves L3: a 4-band
allpass-compensated Linkwitz-Riley split feeds per-band look-ahead brickwalls,
summed into a true-peak-aware final brickwall, with an ARC-style auto release
(AUTO) and inter-sample-peak ceiling (TP) — see
`docs/L3_LIMITER_RESEARCH.md`. DSP lives in `Source/DSP/`.

## Building

Requires a recent JUCE (8.x) and CMake 3.22+. The build is cross-platform:
macOS produces **AU + VST3 + Standalone**, Windows produces **VST3 +
Standalone** (AU is macOS-only).

### JUCE location

You don't have to install JUCE by hand. CMake resolves it two ways, in order:

1. **A local clone**, if `CUERACK_JUCE_PATH` points at one. The per-OS default
   is `C:/JUCE` (Windows), `/Users/jerryvolpe/Documents/JUCE` (macOS), or
   `~/JUCE` (Linux). Override it with a CMake flag
   (`-DCUERACK_JUCE_PATH=/path/to/JUCE`), the `CUERACK_JUCE_PATH` environment
   variable, or CLion's CMake options.
2. **Automatic download.** If no local clone is found, CMake fetches a pinned
   JUCE release (FetchContent) on first configure — no manual setup. The
   version is `CUERACK_JUCE_VERSION` in `CMakeLists.txt` (default `8.0.4`);
   change that tag to move JUCE versions.

So a fresh Windows checkout builds with zero JUCE setup — just configure and
the first run pulls JUCE automatically.

### macOS (CLion)

1. First build after a restructure: **Tools > CMake > Reset Cache and Reload
   Project** (an old cache can still reference the template project).
2. Build `CUERACK_Standalone` to see the UI, or `CUERACK_AU` / `CUERACK_VST3`
   for a DAW. `CUERACK_COPY_AFTER_BUILD` (defaults to `ON` on macOS) installs plugins to
   `~/Library/Audio/Plug-Ins` automatically.

### Windows (Visual Studio / CLion / PowerShell)

1. Install Visual Studio 2022 (Desktop C++ workload) and CMake. JUCE is
   optional to install — if you don't have a clone at `C:\JUCE`, CMake
   downloads it automatically (see *JUCE location* above).
2. Configure and build using the PowerShell script or CMake directly:

   ```powershell
   # Automated build (discovers toolchain & builds Release binaries)
   .\build.ps1

   # Build binaries and package the Inno Setup Windows installer
   .\build.ps1 -Package
   ```

   Or via CMake directly:
   ```powershell
   cmake -B cmake-build-release -DCMAKE_BUILD_TYPE=Release
   cmake --build cmake-build-release --config Release --target CUERACK_All
   ```

   Or open the folder in Visual Studio / CLion and build the `CUERACK_All`
   (or individual `CUERACK_Standalone` / `CUERACK_VST3`) target.
3. `CUERACK_COPY_AFTER_BUILD` defaults to `OFF` on Windows to avoid permission errors
   when not running as Administrator. If you run your IDE/terminal as Administrator, you
   can configure CMake with `-DCUERACK_COPY_AFTER_BUILD=ON` to automatically install the VST3
   to the system VST3 folder (`C:\Program Files\Common Files\VST3`) on build.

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
    RackPatchBay.*         animated signal-order cables and FX jack field
    Modules/*.h            12 FX panels plus CUE and master
```

## UI notes

- **Light / dark themes.** The header **LIGHT/DARK** button swaps a warm-paper
  light theme and the original charcoal dark theme. The choice persists inside
  the plugin state (`uiTheme`). Foundation colours live in `cue::colours` and
  are swapped at runtime by `cue::applyTheme()`; module accent hues are
  theme-invariant so each panel keeps its identity.
- Modules (MASTER included) re-flow into a weighted two-row grid; drag a panel
  header to reorder, or remove it with the header "x" (it parks in the bottom
  toolbar as a chip).
- Stepped knobs (EQ frequencies, comp ratio/attack/knee/thrust) mirror the API
  hardware switches. Drag any knob to see its value in a popup.
- HALFTIME can tempo-sync its grain window to the host in bars (SYNC + BARS:
  1/2, 1, 2, 4, 8); unsynced it uses the WINDOW ms knob.
- The animated patch bay mirrors the draggable DSP order with fixed FX jacks,
  colour-coded cables, bypass state, and directional signal pulses.
- The performance strip adds latency-matched global **RACK** bypass and **MIX**,
  plus four automatable preset macros: **CHARACTER**, **MOTION**, **SPACE**, and
  **FINISH**.
- The header includes categorized factory/user rack browsing, previous/next,
  named saves, parameter undo/redo, and two complete A/B comparison snapshots.
- Factory starting points are organized for mix bus, vocal, drum, bass/808,
  sample, utility, and creative workflows.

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

CUE RACK checks for a newer release **once per launch**, and whenever the user
asks:

- **Automatic:** the first editor opened in a process kicks off one quiet
  check. It never opens a dialog — if something newer exists, the header's
  version button becomes `UPDATE -> v0.1.2` in the accent colour; if the check
  fails or the build is current, nothing is said at all. The check is
  rate-limited process-wide, so a session restoring twenty instances makes one
  request, and a successful check stands for 24 hours (a failed one retries
  after 15 minutes, since "offline right now" clears itself).
- **Manual:** clicking the header's **version button** (top-right, e.g.
  `v2.0.0`) always runs a fresh check and always reports the outcome in a
  dialog — including "you're up to date" and any error.
`Source/UI/UpdateChecker.*` calls
`api.github.com/repos/cuevst-cmd/CUERACK2/releases/latest`, compares the tag to
the running build, and — if newer — offers to open the installer download. It
picks the release asset that matches the running OS (`.pkg` on macOS,
`.exe`/`.msi` on Windows), so a single release can carry both installers.
Nothing installs automatically; the user is sent to the download. The repo
owner/name are set via `CUERACK_GH_OWNER` / `CUERACK_GH_REPO` in `CMakeLists.txt`.

**The repository it points at must be publicly readable.** The updater calls
the GitHub API with no credentials, and a private repo answers `404` to
anonymous callers exactly as a non-existent one does — so every check fails
with "no published release found". The same applies to the `browser_download_url`
the result carries: a private repo's assets cannot be downloaded from a browser
that is not signed in. Two other things GitHub hides from
`/releases/latest`: **draft** releases, and releases marked **pre-release** —
`release.sh` / `release.ps1` create neither. A pushed git tag on its own is not
a release and will not be seen.
