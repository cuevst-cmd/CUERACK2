#!/bin/bash
# Locates a cmake binary (Homebrew, CLion bundle, CMake.app, Xcode) and builds
# the native-UI CUE RACK.
#
# Run:  bash ~/Documents/CUERACK/build_native.sh

set -u
cd "$(dirname "$0")"

# ---- sanity: did apply_native_ui.sh run? ------------------------------------
if grep -q "WebBrowserComponent" Source/PluginEditor.h 2>/dev/null; then
    echo "ERROR: Source/PluginEditor.h is still the web version."
    echo "Run:  bash ~/Documents/CUERACK/apply_native_ui.sh"
    exit 1
fi

# ---- find cmake -------------------------------------------------------------
CMAKE=""
for candidate in \
    /opt/homebrew/bin/cmake \
    /usr/local/bin/cmake \
    /Applications/CMake.app/Contents/bin/cmake \
    "$HOME/Applications/CMake.app/Contents/bin/cmake" \
    /Applications/CLion.app/Contents/bin/cmake/mac/*/bin/cmake \
    "$HOME/Applications/CLion.app/Contents/bin/cmake/mac/"*/bin/cmake \
    "$HOME/Library/Application Support/JetBrains/Toolbox/apps/"*/bin/cmake/mac/*/bin/cmake \
    "$HOME/Library/Application Support/JetBrains/Toolbox/apps/CLion/"*/*/CLion.app/Contents/bin/cmake/mac/*/bin/cmake \
    /Applications/Xcode.app/Contents/Developer/usr/bin/cmake
do
    if [ -x "$candidate" ]; then
        CMAKE="$candidate"
        break
    fi
done

if [ -z "$CMAKE" ]; then
    echo "No cmake found in the usual places. Searching the whole disk (slow-ish)..."
    CMAKE="$(find /Applications "$HOME/Applications" "$HOME/Library/Application Support/JetBrains" \
             -name cmake -type f -perm -u+x 2>/dev/null | head -1)"
fi

if [ -z "$CMAKE" ]; then
    echo
    echo "Still no cmake. Install it with either:"
    echo "  brew install cmake"
    echo "  (or open the project in CLion and build there)"
    exit 1
fi

echo "Using cmake: $CMAKE"
"$CMAKE" --version | head -1
echo

# ---- configure + build ------------------------------------------------------
"$CMAKE" -B build -DCMAKE_BUILD_TYPE=Release || exit 1
echo
"$CMAKE" --build build --target CUERACK_All -j8
