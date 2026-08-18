#!/bin/bash
# Finds the last commit where Source/PluginEditor was still native JUCE
# (i.e. before the WebBrowserComponent rewrite) and extracts that snapshot
# into .recover/ so it can be reviewed and merged back.
#
# Run:  bash ~/Documents/CUERACK/recover_native_ui.sh

set -u
cd "$(dirname "$0")" || exit 1

rm -rf .recover
mkdir -p .recover

echo "=== history of Source/PluginEditor.cpp (newest first) ==="
for c in $(git rev-list HEAD -- Source/PluginEditor.cpp); do
    if git show "$c:Source/PluginEditor.h" 2>/dev/null | grep -q "WebBrowserComponent"; then
        kind="WEB"
    else
        kind="NATIVE"
    fi
    printf '%-8s %s  %s\n' "$kind" "$(git log -1 --format='%h %ad' --date=short "$c")" \
        "$(git log -1 --format='%s' "$c")"
done

echo
echo "=== extracting last NATIVE snapshot ==="
found=""
for c in $(git rev-list HEAD -- Source/PluginEditor.cpp); do
    if ! git show "$c:Source/PluginEditor.h" 2>/dev/null | grep -q "WebBrowserComponent"; then
        found="$c"
        break
    fi
done

if [ -z "$found" ]; then
    echo "No native version of PluginEditor found in history."
    echo "Dumping the OLDEST version instead for inspection:"
    found="$(git rev-list HEAD -- Source/PluginEditor.cpp | tail -1)"
fi

echo "Using commit: $(git log -1 --oneline "$found")"
git archive "$found" Source CMakeLists.txt | tar -x -C .recover
echo
echo "=== extracted into .recover/ ==="
find .recover -type f | sed 's|^|  |'
