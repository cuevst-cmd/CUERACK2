#!/bin/bash
# Restores the full UI layer from commit 0dab949 ("limiter") — the grid rack
# with CUE as a card and no macro strip — while keeping the current DSP,
# Parameters.h and PluginProcessor.
#
# Run:  bash ~/Documents/CUERACK/apply_grid_ui.sh

set -eu
cd "$(dirname "$0")"

if [ ! -f .recover_v1/Source/PluginEditor.cpp ]; then
    echo "ERROR: .recover_v1/ is missing. Run find_grid_ui.sh first."
    exit 1
fi

echo "--> backing up the current UI layer to .ui_backup/"
rm -rf .ui_backup
mkdir -p .ui_backup/Source
cp -R Source/UI .ui_backup/Source/UI
cp Source/PluginEditor.h .ui_backup/Source/
cp Source/PluginEditor.cpp .ui_backup/Source/

echo "--> replacing Source/UI and PluginEditor from $(cat .recover_v1/COMMIT | cut -c1-7)"
rm -rf Source/UI
cp -R .recover_v1/Source/UI Source/UI
cp .recover_v1/Source/PluginEditor.h   Source/PluginEditor.h
cp .recover_v1/Source/PluginEditor.cpp Source/PluginEditor.cpp

# ---- reconcile against the current processor / parameter layout -------------

echo "--> patch 1: meter reset hook was renamed"
sed -i '' 's/resetIntegratedLoudness/resetLoudnessMeasurement/g' Source/PluginEditor.cpp

echo "--> patch 2: EQ band frequencies are continuous floats now, not choices"
sed -i '' \
  's/addChoiceFader (pid::eqB\([1-4]\)Freq, "FREQ", eqB\1Freqs, " HZ")/addFader (pid::eqB\1Freq, "FREQ", " HZ")/g' \
  Source/UI/Modules/EQPanel.h

echo
echo "=== verification ==="

echo -n "  stale eqB*Freqs references: "
grep -c "eqB[1-4]Freqs" Source/UI/Modules/EQPanel.h || true

echo -n "  stale resetIntegratedLoudness: "
grep -rc "resetIntegratedLoudness" Source/ || true

echo -n "  RackPresetManager / RackPatchBay left behind: "
ls Source/UI/RackPresetManager.* Source/UI/RackPatchBay.* 2>/dev/null || echo "none (good)"

echo
echo "  UI files now in tree:"
ls Source/UI Source/UI/Modules | sed 's|^|    |'

echo
echo "Now build in CLion (Build > Rebuild Project), or:"
echo "  bash ~/Documents/CUERACK/build_native.sh"
