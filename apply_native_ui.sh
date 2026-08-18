#!/bin/bash
# Swaps the recovered native JUCE editor back in and removes the web UI.
# Source edits to PluginProcessor.* and CMakeLists.txt are already applied.
#
# Run:  bash ~/Documents/CUERACK/apply_native_ui.sh

set -eu
cd "$(dirname "$0")"

if [ ! -f .recover/Source/PluginEditor.cpp ]; then
    echo "ERROR: .recover/ is missing. Run recover_native_ui.sh first."
    exit 1
fi

echo "--> restoring native PluginEditor from commit 4b9954c"
cp .recover/Source/PluginEditor.h   Source/PluginEditor.h
cp .recover/Source/PluginEditor.cpp Source/PluginEditor.cpp

# The meter-reset hook was renamed after the native editor was written.
echo "--> patching renamed processor API (resetIntegratedLoudness -> resetLoudnessMeasurement)"
sed -i '' 's/resetIntegratedLoudness/resetLoudnessMeasurement/g' Source/PluginEditor.cpp

echo "--> removing web UI"
rm -rf web_ui
rm -f profile.html profile_preview.html

echo "--> clearing stale build trees (they cache the WebView2 config + web BinaryData)"
rm -rf build cmake-build-debug

echo
echo "Done. Remaining web references (should be none):"
grep -rn "WebBrowserComponent\|WebSliderRelay\|web_ui\|NEEDS_WEB_BROWSER" \
    Source CMakeLists.txt || echo "  (clean)"

echo
echo "Now configure + build:"
echo "  cmake -B build -DCMAKE_BUILD_TYPE=Release"
echo "  cmake --build build --target CUERACK_All -j8"
