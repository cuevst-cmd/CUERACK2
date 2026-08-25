#!/bin/bash

# ==============================================================================
# CUERACK Release Script
# ==============================================================================
# One command to cut a release that the in-app updater can find:
#
#   1. reads the version from CMakeLists.txt (single source of truth)
#   2. builds the Release binaries
#   3. signs + notarizes the installer (build_pkg.sh)
#   4. tags the commit  vX.Y.Z  and pushes it
#   5. creates a GitHub Release and uploads CUERACK-X.Y.Z.pkg
#
# The plugin's "CHECK FOR UPDATES" button calls the GitHub API for the latest
# release; step 5 is what makes a new version show up there.
#
# PREREQUISITES:
#   - Signing certs + notary profile configured (see build_pkg.sh)
#   - Optional: GitHub CLI, logged in (gh auth login). Without it the script
#     builds, notarizes and tags as usual, then prints the two-minute manual
#     steps for publishing the release on github.com. No Homebrew? Grab the
#     macOS .pkg from https://github.com/cli/cli/releases/latest
#
# The repository must be PUBLIC for the in-app updater to see the release:
# the plugin queries the GitHub API with no credentials.
#
# USAGE:
#   ./release.sh                 # release the version currently in CMakeLists
#   ./release.sh --notes "..."   # supply custom release notes
# ==============================================================================

set -e

GREEN='\033[0;32m'; BLUE='\033[0;34m'; YELLOW='\033[1;33m'; RED='\033[0;31m'; NC='\033[0m'

REPO="cuevst-cmd/CUERACK2"
NOTES=""

while [[ $# -gt 0 ]]; do
    case "$1" in
        --notes) NOTES="$2"; shift 2 ;;
        *) echo -e "${RED}Unknown argument: $1${NC}"; exit 1 ;;
    esac
done

# ------------------------------------------------------------------------------
# 1. Resolve version + tag
# ------------------------------------------------------------------------------
VERSION="$(sed -n 's/^project(CUERACK VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)"
if [ -z "$VERSION" ]; then
    echo -e "${RED}[-] Could not read version from CMakeLists.txt${NC}"; exit 1
fi
TAG="v${VERSION}"
PKG="./dist/output/CUERACK-${VERSION}.pkg"

echo -e "${BLUE}=== Releasing CUE RACK ${TAG} ===${NC}"

# ------------------------------------------------------------------------------
# 2. Pre-flight checks
# ------------------------------------------------------------------------------
# gh is the convenient path, not a hard requirement: without it the script
# still builds, notarizes and tags, then prints what to do on github.com.
HAVE_GH=1
command -v gh >/dev/null 2>&1 || HAVE_GH=0
if [ "$HAVE_GH" -eq 0 ]; then
    echo -e "${YELLOW}[!] GitHub CLI (gh) not found.${NC}"
    echo -e "${YELLOW}    Everything up to publishing still runs; finish on github.com${NC}"
    echo -e "${YELLOW}    with the steps printed at the end (or install gh first).${NC}"
fi

# The in-app updater calls the GitHub API without credentials, so a private
# repository hides its releases from every user exactly as an empty one would.
# Catch that here rather than after shipping.
VISIBILITY="$(curl -s -o /dev/null -w '%{http_code}' -m 15 \
              -H 'User-Agent: CUERACK-release' "https://api.github.com/repos/${REPO}")"
if [ "$VISIBILITY" != "200" ]; then
    echo -e "${YELLOW}[!] https://github.com/${REPO} is not publicly readable (HTTP ${VISIBILITY}).${NC}"
    echo -e "${YELLOW}    The release will publish, but the in-app updater cannot see it${NC}"
    echo -e "${YELLOW}    and neither can anyone downloading the installer.${NC}"
    echo -e "${YELLOW}    Fix: Settings -> General -> Danger Zone -> Change visibility -> Public.${NC}"
fi

if [ -n "$(git status --porcelain)" ]; then
    echo -e "${RED}[-] Working tree is dirty. Commit or stash before releasing.${NC}"
    git status --short
    exit 1
fi

if git rev-parse "$TAG" >/dev/null 2>&1; then
    echo -e "${YELLOW}[!] Tag ${TAG} already exists.${NC}"
    echo -e "${YELLOW}    Bump project(CUERACK VERSION ...) in CMakeLists.txt first.${NC}"
    exit 1
fi

# ------------------------------------------------------------------------------
# 3. Build Release binaries
# ------------------------------------------------------------------------------
echo -e "${BLUE}[*] Configuring + building Release...${NC}"
cmake -B cmake-build-release -DCMAKE_BUILD_TYPE=Release
cmake --build cmake-build-release --config Release --target CUERACK_All

# ------------------------------------------------------------------------------
# 4. Sign + notarize the installer
# ------------------------------------------------------------------------------
echo -e "${BLUE}[*] Packaging + notarizing installer...${NC}"
./build_pkg.sh

if [ ! -f "$PKG" ]; then
    echo -e "${RED}[-] Expected installer not found at ${PKG}${NC}"; exit 1
fi

# ------------------------------------------------------------------------------
# 5. Tag + push
# ------------------------------------------------------------------------------
echo -e "${BLUE}[*] Tagging ${TAG} and pushing...${NC}"
git tag -a "$TAG" -m "CUE RACK ${TAG}"
git push origin "$TAG"

# ------------------------------------------------------------------------------
# 6. Create the GitHub Release with the installer attached
# ------------------------------------------------------------------------------
echo -e "${BLUE}[*] Creating GitHub Release...${NC}"
if [ -z "$NOTES" ]; then
    NOTES="CUE RACK ${TAG}. Download the installer below and run it to update."
fi

if [ "$HAVE_GH" -eq 1 ]; then
    gh release create "$TAG" "$PKG" \
        --repo "$REPO" \
        --title "CUE RACK ${TAG}" \
        --notes "$NOTES"
else
    echo -e "${YELLOW}[!] No gh — finish the release by hand:${NC}"
    echo -e "${YELLOW}    1. open  https://github.com/${REPO}/releases/new?tag=${TAG}${NC}"
    echo -e "${YELLOW}    2. title: CUE RACK ${TAG}${NC}"
    echo -e "${YELLOW}    3. attach: $(cd "$(dirname "$PKG")" && pwd)/$(basename "$PKG")${NC}"
    echo -e "${YELLOW}    4. Publish release - NOT a draft and NOT a pre-release, or${NC}"
    echo -e "${YELLOW}       the updater's /releases/latest call will not see it.${NC}"
    exit 0
fi

echo -e "${GREEN}=== Released ${TAG} ===${NC}"
echo -e "${GREEN}    https://github.com/${REPO}/releases/tag/${TAG}${NC}"
echo -e "${GREEN}    The in-app updater will now offer this version to users.${NC}"
