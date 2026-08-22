#!/usr/bin/env bash
# =============================================================================
# CUE RACK — clean, build, install.
#
#   ./build.sh              universal build (Intel + Apple Silicon), full clean
#   ./build.sh --fast       native arch only, incremental. Dev loop.
#   ./build.sh --tests      run the DSP + meter harnesses, then build
#   ./build.sh --clean-only remove stale installs and stop
#   ./build.sh --yes        skip the deletion confirmation
#
# Stale bundles are the usual reason a rebuilt plugin "doesn't change" in a
# host: the DAW loads whichever copy it scanned first. This removes every
# CUE RACK it can find before building a fresh one.
# =============================================================================

set -euo pipefail

REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD_DIR="$REPO/build"
PRODUCT="CUE RACK"

UNIVERSAL=ON
CLEAN_BUILD=1
RUN_TESTS=0
CLEAN_ONLY=0
ASSUME_YES=0

for arg in "$@"; do
    case "$arg" in
        --fast)       UNIVERSAL=OFF; CLEAN_BUILD=0 ;;
        --tests)      RUN_TESTS=1 ;;
        --clean-only) CLEAN_ONLY=1 ;;
        --yes|-y)     ASSUME_YES=1 ;;
        *) echo "unknown option: $arg" >&2; exit 2 ;;
    esac
done

bold() { printf '\033[1m%s\033[0m\n' "$1"; }
warn() { printf '\033[33m%s\033[0m\n' "$1"; }
die()  { printf '\033[31m%s\033[0m\n' "$1" >&2; exit 1; }

[[ "$(uname)" == "Darwin" ]] || die "This script targets macOS."
command -v cmake >/dev/null || die "cmake not found. brew install cmake"
xcode-select -p >/dev/null 2>&1 || die "Xcode command line tools missing. xcode-select --install"

# -----------------------------------------------------------------------------
# 1. Find every installed CUE RACK / CUERACK bundle.
# -----------------------------------------------------------------------------
bold "==> Scanning for existing CUE RACK installs"

SEARCH_DIRS=(
    "$HOME/Library/Audio/Plug-Ins/VST3"
    "$HOME/Library/Audio/Plug-Ins/Components"
    "/Library/Audio/Plug-Ins/VST3"
    "/Library/Audio/Plug-Ins/Components"
    "$HOME/Library/Application Support/Avid/Audio/Plug-Ins"
    "/Library/Application Support/Avid/Audio/Plug-Ins"
)

STALE=()
for dir in "${SEARCH_DIRS[@]}"; do
    [[ -d "$dir" ]] || continue
    while IFS= read -r -d '' hit; do
        STALE+=("$hit")
    done < <(find "$dir" -maxdepth 2 \
                  \( -iname 'cue*rack*.vst3' -o -iname 'cue*rack*.component' \
                     -o -iname 'cuerack*.vst3' -o -iname 'cuerack*.component' \) \
                  -print0 2>/dev/null)
done

# Old build trees inside the repo — a host pointed at one of these will keep
# loading it no matter what lands in ~/Library.
while IFS= read -r -d '' hit; do
    STALE+=("$hit")
done < <(find "$REPO" -maxdepth 6 \
              \( -iname '*.vst3' -o -iname '*.component' \) \
              -not -path "$BUILD_DIR/*" -print0 2>/dev/null)

if [[ ${#STALE[@]} -eq 0 ]]; then
    echo "    none found."
else
    printf '    %s\n' "${STALE[@]}"
    echo
    if [[ $ASSUME_YES -eq 0 ]]; then
        read -r -p "Delete these ${#STALE[@]} item(s)? [y/N] " reply
        [[ "$reply" =~ ^[Yy]$ ]] || die "Aborted — nothing deleted."
    fi
    for path in "${STALE[@]}"; do
        if [[ -w "$(dirname "$path")" ]]; then
            rm -rf "$path" && echo "    removed $path"
        else
            warn "    needs sudo: $path"
            sudo rm -rf "$path" && echo "    removed $path"
        fi
    done
fi

# AU component cache. Stale entries make auval and Logic report a plugin that
# no longer exists; harmless for FL Studio but free to clear.
rm -rf "$HOME/Library/Caches/AudioUnitCache" 2>/dev/null || true
killall -9 AudioComponentRegistrar 2>/dev/null || true

[[ $CLEAN_ONLY -eq 1 ]] && { bold "==> Clean only. Done."; exit 0; }

# -----------------------------------------------------------------------------
# 2. Configure
# -----------------------------------------------------------------------------
if [[ $CLEAN_BUILD -eq 1 && -d "$BUILD_DIR" ]]; then
    bold "==> Removing previous build tree"
    rm -rf "$BUILD_DIR"
fi

bold "==> Configuring (universal=$UNIVERSAL, tests=$RUN_TESTS)"
CMAKE_ARGS=(
    -S "$REPO" -B "$BUILD_DIR"
    -DCMAKE_BUILD_TYPE=Release
    -DCUERACK_UNIVERSAL="$UNIVERSAL"
    -DCUERACK_COPY_AFTER_BUILD=ON
)
[[ $RUN_TESTS -eq 1 ]] && CMAKE_ARGS+=(-DCUERACK_BUILD_DSP_TESTS=ON)

cmake "${CMAKE_ARGS[@]}"

# -----------------------------------------------------------------------------
# 3. Tests before the plugin — no point loading a meter that fails calibration
# -----------------------------------------------------------------------------
if [[ $RUN_TESTS -eq 1 ]]; then
    bold "==> Building and running DSP harnesses"
    cmake --build "$BUILD_DIR" --target CUERACK_MeterTests CUERACK_DynamicsTests \
          CUERACK_QualityTests \
          --config Release --parallel "$(sysctl -n hw.ncpu)"

    METER_BIN="$(find "$BUILD_DIR" -type f -name 'CUE RACK Meter Tests' -perm +111 | head -n1)"
    DYN_BIN="$(find "$BUILD_DIR" -type f -name 'CUE RACK Dynamics Tests' -perm +111 | head -n1)"
    QUALITY_BIN="$(find "$BUILD_DIR" -type f -name 'CUE RACK Quality Tests' -perm +111 | head -n1)"

    [[ -n "$METER_BIN"   ]] && "$METER_BIN"
    [[ -n "$DYN_BIN"     ]] && "$DYN_BIN"
    [[ -n "$QUALITY_BIN" ]] && "$QUALITY_BIN"
fi

# -----------------------------------------------------------------------------
# 4. Build the VST3
# -----------------------------------------------------------------------------
bold "==> Building $PRODUCT VST3"
cmake --build "$BUILD_DIR" --target CUERACK_VST3 \
      --config Release --parallel "$(sysctl -n hw.ncpu)"

# -----------------------------------------------------------------------------
# 5. Verify what actually landed
# -----------------------------------------------------------------------------
INSTALLED="$HOME/Library/Audio/Plug-Ins/VST3/$PRODUCT.vst3"
BINARY="$INSTALLED/Contents/MacOS/$PRODUCT"

bold "==> Verifying"
[[ -d "$INSTALLED" ]] || die "Expected bundle not found at $INSTALLED"
[[ -f "$BINARY" ]]    || die "Bundle has no executable at $BINARY"

echo "    installed: $INSTALLED"
echo "    built:     $(date -r "$BINARY" '+%Y-%m-%d %H:%M:%S')"
echo -n "    arch:      "; lipo -archs "$BINARY"
echo -n "    signature: "
codesign -dv "$INSTALLED" 2>&1 | grep -E 'Signature|flags' | head -n1 || echo "unsigned"

HOST_ARCH="$(uname -m)"
if ! lipo -archs "$BINARY" | grep -q "$HOST_ARCH"; then
    warn "    WARNING: bundle has no $HOST_ARCH slice."
fi

cat <<EOF

$(bold "Done.")

In FL Studio:
  Options > Manage plugins > tick "Verify plugin signatures" off if it hangs,
  then Find installed plugins with "Rescan previously verified plugins" ON.
  The plugin is "CUE RACK" under Effects.

If it still loads the old UI, FL cached the scan result — hit
"Reset & rescan all" in that same dialog.
EOF
