#!/bin/bash

# ==============================================================================
# CUERACK macOS Packaging, Code Signing, and Notarization Script
# ==============================================================================
# 
# This script bundles the compiled CUERACK plugin formats (AU, VST3, Standalone)
# into a signed and notarized macOS installer (.pkg).
#
# PREREQUISITES:
# 1. Xcode command-line tools installed.
# 2. Apple Developer ID Application & Installer certificates installed in keychain.
# 3. An app-specific password generated for your Apple ID (appleid.apple.com).
# ==============================================================================

set -e # Exit immediately if a command exits with a non-zero status

# ------------------------------------------------------------------------------
# 1. Configuration - Modify these values to match your developer profile
# ------------------------------------------------------------------------------
DEVELOPER_ID_APP="Developer ID Application: JERRY OTTAVIO VOLPE (KUU9K5SWA8)"
DEVELOPER_ID_INST="Developer ID Installer: JERRY OTTAVIO VOLPE (KUU9K5SWA8)"
NOTARY_PROFILE="cue-notary" # Existing keychain profile

# Paths
BUILD_DIR="./cmake-build-release"
ARTEFACTS_DIR="$BUILD_DIR/CUERACK_artefacts/Release"
STAGING_DIR="./dist/staging"
PKG_OUTPUT_DIR="./dist/output"
PKG_IDENTIFIER="com.cue.cuerack.pkg"

# Single source of truth: read the version straight from CMakeLists.txt so the
# installer, the binary, and the GitHub release tag can never drift apart.
VERSION="$(sed -n 's/^project(CUERACK VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)"
VERSION="${VERSION:-0.0.0}"
PKG_NAME="CUERACK-${VERSION}.pkg"

# Colors for terminal output
GREEN='\033[0;32m'
BLUE='\033[0;34m'
YELLOW='\033[1;33m'
RED='\033[0;31m'
NC='\033[0m' # No Color

echo -e "${BLUE}=== Starting CUERACK macOS Packaging Flow ===${NC}"

# Check certificates availability
echo -e "${BLUE}[*] Verifying signing certificates...${NC}"
if ! security find-certificate -c "$DEVELOPER_ID_APP" >/dev/null 2>&1; then
    echo -e "${YELLOW}[!] Warning: Certificate '$DEVELOPER_ID_APP' not found in keychain.${NC}"
    echo -e "${YELLOW}    Please update build_pkg.sh with your active Developer ID Application certificate name.${NC}"
fi
if ! security find-certificate -c "$DEVELOPER_ID_INST" >/dev/null 2>&1; then
    echo -e "${YELLOW}[!] Warning: Certificate '$DEVELOPER_ID_INST' not found in keychain.${NC}"
    echo -e "${YELLOW}    Please update build_pkg.sh with your active Developer ID Installer certificate name.${NC}"
fi

# ------------------------------------------------------------------------------
# 2. Staging the Directory Structure
# ------------------------------------------------------------------------------
echo -e "${BLUE}[*] Preparing staging directories...${NC}"
rm -rf "$STAGING_DIR"
mkdir -p "$STAGING_DIR/Library/Audio/Plug-Ins/Components"
mkdir -p "$STAGING_DIR/Library/Audio/Plug-Ins/VST3"
mkdir -p "$STAGING_DIR/Applications"
mkdir -p "$PKG_OUTPUT_DIR"

# Check and Copy AU (.component)
if [ -d "$ARTEFACTS_DIR/AU/CUE RACK.component" ]; then
    echo -e "${GREEN}[+] Copying AU plugin...${NC}"
    cp -R "$ARTEFACTS_DIR/AU/CUE RACK.component" "$STAGING_DIR/Library/Audio/Plug-Ins/Components/"
else
    echo -e "${RED}[-] Error: AU plugin not found at $ARTEFACTS_DIR/AU/CUE RACK.component${NC}"
    exit 1
fi

# Check and Copy VST3 (.vst3)
if [ -d "$ARTEFACTS_DIR/VST3/CUE RACK.vst3" ]; then
    echo -e "${GREEN}[+] Copying VST3 plugin...${NC}"
    cp -R "$ARTEFACTS_DIR/VST3/CUE RACK.vst3" "$STAGING_DIR/Library/Audio/Plug-Ins/VST3/"
else
    echo -e "${RED}[-] Error: VST3 plugin not found at $ARTEFACTS_DIR/VST3/CUE RACK.vst3${NC}"
    exit 1
fi

# Check and Copy Standalone (.app)
if [ -d "$ARTEFACTS_DIR/Standalone/CUE RACK.app" ]; then
    echo -e "${GREEN}[+] Copying Standalone App...${NC}"
    cp -R "$ARTEFACTS_DIR/Standalone/CUE RACK.app" "$STAGING_DIR/Applications/"
else
    echo -e "${RED}[-] Error: Standalone App not found at $ARTEFACTS_DIR/Standalone/CUE RACK.app${NC}"
    exit 1
fi

# ------------------------------------------------------------------------------
# 2b. Verify each binary is a Universal (x86_64 + arm64) build
# ------------------------------------------------------------------------------
echo -e "${BLUE}[*] Verifying universal (Intel + Apple Silicon) slices...${NC}"
verify_universal() {
    local bin="$1"
    local archs
    archs="$(lipo -archs "$bin" 2>/dev/null)"
    echo -e "    $(basename "$bin"): ${archs}"
    if [[ "$archs" != *"x86_64"* || "$archs" != *"arm64"* ]]; then
        echo -e "${RED}[-] Error: '$bin' is not universal (found: ${archs:-none}).${NC}"
        echo -e "${RED}    Rebuild with -DCUERACK_UNIVERSAL=ON before packaging.${NC}"
        exit 1
    fi
}
verify_universal "$STAGING_DIR/Library/Audio/Plug-Ins/Components/CUE RACK.component/Contents/MacOS/CUE RACK"
verify_universal "$STAGING_DIR/Library/Audio/Plug-Ins/VST3/CUE RACK.vst3/Contents/MacOS/CUE RACK"
verify_universal "$STAGING_DIR/Applications/CUE RACK.app/Contents/MacOS/CUE RACK"
echo -e "${GREEN}[+] All binaries are universal.${NC}"

# ------------------------------------------------------------------------------
# 3. Code Signing the Binaries (Required for Notarization)
# ------------------------------------------------------------------------------
echo -e "${BLUE}[*] Code signing plugin bundles with Developer ID Application...${NC}"

# Sign the AU plugin
echo -e "    Signing AU..."
codesign --force --sign "$DEVELOPER_ID_APP" \
         --options runtime --timestamp \
         "$STAGING_DIR/Library/Audio/Plug-Ins/Components/CUE RACK.component"

# Sign the VST3 plugin
echo -e "    Signing VST3..."
codesign --force --sign "$DEVELOPER_ID_APP" \
         --options runtime --timestamp \
         "$STAGING_DIR/Library/Audio/Plug-Ins/VST3/CUE RACK.vst3"

# Sign the Standalone App
echo -e "    Signing Standalone App..."
codesign --force --sign "$DEVELOPER_ID_APP" \
         --options runtime --timestamp \
         "$STAGING_DIR/Applications/CUE RACK.app"

# Verify signatures
echo -e "${BLUE}[*] Verifying signatures...${NC}"
codesign --verify --verbose "$STAGING_DIR/Library/Audio/Plug-Ins/Components/CUE RACK.component"
codesign --verify --verbose "$STAGING_DIR/Library/Audio/Plug-Ins/VST3/CUE RACK.vst3"
codesign --verify --verbose "$STAGING_DIR/Applications/CUE RACK.app"

# ------------------------------------------------------------------------------
# 4. Building the Installer (.pkg)
# ------------------------------------------------------------------------------
echo -e "${BLUE}[*] Building installer package...${NC}"
# Generate unsigned installer containing the root files
pkgbuild --root "$STAGING_DIR" \
         --identifier "$PKG_IDENTIFIER" \
         --version "$VERSION" \
         --install-location "/" \
         "./dist/unsigned.pkg"

# Sign the installer .pkg
echo -e "${BLUE}[*] Signing installer package with Developer ID Installer...${NC}"
productsign --sign "$DEVELOPER_ID_INST" \
            "./dist/unsigned.pkg" \
            "$PKG_OUTPUT_DIR/$PKG_NAME"

rm "./dist/unsigned.pkg"

echo -e "${GREEN}[+] Signed package created at: $PKG_OUTPUT_DIR/$PKG_NAME${NC}"

# ------------------------------------------------------------------------------
# 5. Notarizing the Installer Package
# ------------------------------------------------------------------------------
echo -e "${BLUE}[*] Submitting to Apple Notarization Service...${NC}"
echo -e "${YELLOW}    (This may take a minute or two to upload and process)${NC}"

# Submit the package for notarization using the existing keychain profile
NOTARY_SUBMIT_CMD="xcrun notarytool submit \"$PKG_OUTPUT_DIR/$PKG_NAME\" --keychain-profile \"$NOTARY_PROFILE\" --wait"
echo -e "    Running: $NOTARY_SUBMIT_CMD"

# Run notary submit and capture log / result
if eval "$NOTARY_SUBMIT_CMD"; then
    echo -e "${GREEN}[+] Notarization successful!${NC}"
else
    echo -e "${RED}[-] Notarization failed. Displaying submission log...${NC}"
    # Retrieve submission log (this command will output the log details)
    xcrun notarytool history --keychain-profile "$NOTARY_PROFILE" | head -n 10
    exit 1
fi

# ------------------------------------------------------------------------------
# 6. Stapling Notarization Ticket
# ------------------------------------------------------------------------------
echo -e "${BLUE}[*] Stapling notarization ticket to the package...${NC}"
xcrun stapler staple "$PKG_OUTPUT_DIR/$PKG_NAME"

# Verify stapler
xcrun stapler validate "$PKG_OUTPUT_DIR/$PKG_NAME"

echo -e "${GREEN}=== Build, Signing, and Notarization Completed Successfully! ===${NC}"
echo -e "${GREEN}    Ready to ship: $PKG_OUTPUT_DIR/$PKG_NAME${NC}"
