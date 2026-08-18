#!/bin/bash
# Fingerprints every commit against the screenshotted UI:
#   - bottom toolbar reads "ALL MODULES RACKED" / "SAVE RACK"
#   - CUE is a rack card (OrbPanel), not a header visual
#   - no GLOBAL PERFORMANCE macro strip
# Extracts the best match into .recover_v1/ plus the diffs needed to
# reconcile it against the current DSP.
#
# Run:  bash ~/Documents/CUERACK/find_grid_ui.sh

set -u
cd "$(dirname "$0")"

printf '%-9s %-11s %-24s %-10s %-8s %-8s %s\n' \
    SHA DATE SUBJECT TOOLBAR CUE-CARD MACROS VERDICT
echo "---------------------------------------------------------------------------------------"

best=""
for c in $(git rev-list HEAD); do
    ed="$(git show "$c:Source/PluginEditor.cpp" 2>/dev/null)"
    [ -z "$ed" ] && continue
    tb="$(git show "$c:Source/UI/RackToolbar.cpp" 2>/dev/null)"

    if echo "$tb" | grep -qi "ALL MODULES RACKED"; then toolbar="yes"; else toolbar="no"; fi
    if echo "$ed" | grep -q '"CUE"[[:space:]]*,[[:space:]]*&'; then cuecard="yes"; else cuecard="no"; fi
    if echo "$ed" | grep -q "GLOBAL PERFORMANCE"; then macros="yes"; else macros="no"; fi

    verdict=""
    if [ "$toolbar" = "yes" ] && [ "$cuecard" = "yes" ] && [ "$macros" = "no" ]; then
        verdict="** MATCH **"
        [ -z "$best" ] && best="$c"
    fi

    printf '%-9s %-11s %-24.24s %-10s %-8s %-8s %s\n' \
        "$(git log -1 --format=%h "$c")" \
        "$(git log -1 --format=%ad --date=short "$c")" \
        "$(git log -1 --format=%s "$c")" \
        "$toolbar" "$cuecard" "$macros" "$verdict"
done

echo
if [ -z "$best" ]; then
    echo "No commit matched all three fingerprints. Nothing extracted."
    echo "Paste this table back so the right commit can be picked by hand."
    exit 0
fi

echo "Best match: $(git log -1 --oneline "$best")"
echo "--> extracting into .recover_v1/"
rm -rf .recover_v1
mkdir -p .recover_v1
git archive "$best" Source CMakeLists.txt | tar -x -C .recover_v1

echo "--> writing reconciliation diffs (old -> current HEAD)"
git diff "$best" HEAD -- Source/Parameters.h      > .recover_v1/parameters.diff
git diff "$best" HEAD -- Source/PluginProcessor.h > .recover_v1/processor_h.diff
git diff "$best" HEAD --stat -- Source            > .recover_v1/source.stat

echo "$best" > .recover_v1/COMMIT

echo
echo "=== files extracted ==="
find .recover_v1 -type f | sed 's|^|  |' | head -60
echo
echo "=== Source changes since that commit (stat) ==="
cat .recover_v1/source.stat
