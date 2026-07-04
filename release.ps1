<#
==============================================================================
 CUE RACK — Windows Release Script  (mirrors release.sh on macOS)
==============================================================================
 One command to cut a Windows release the in-app updater can find:

   1. reads the version from CMakeLists.txt (single source of truth)
   2. builds the Release binaries (VST3 + Standalone)
   3. compiles the installer (build_installer.ps1)
   4. tags the commit  vX.Y.Z  and pushes it
   5. creates / updates a GitHub Release and uploads
      CUERACK-X.Y.Z-Windows.exe

 The plugin's "CHECK FOR UPDATES" button calls the GitHub API for the latest
 release; on Windows the updater looks for the .exe (or .msi) asset.

 PREREQUISITES:
   - GitHub CLI installed and logged in:  winget install GitHub.cli ; gh auth login
   - Inno Setup 6 installed (see build_installer.ps1)
   - A JUCE checkout; set CUERACK_JUCE_PATH if it is not at C:\JUCE

 USAGE:
   pwsh ./release.ps1
   pwsh ./release.ps1 -Notes "Release notes here"

 NOTE: If a macOS release for the same tag already exists, this uploads the
 Windows installer alongside it (gh release upload --clobber) instead of
 failing. Run this after (or before) release.sh for the same version to ship
 both installers under one tag.
==============================================================================
#>
[CmdletBinding()]
param(
    [string]$Notes = "",
    [string]$Repo  = "cuevst-cmd/CUERACK2"
)

$ErrorActionPreference = "Stop"
$repoRoot = $PSScriptRoot
Set-Location $repoRoot

function Write-Step($msg) { Write-Host "[*] $msg" -ForegroundColor Blue }
function Write-Ok($msg)   { Write-Host "[+] $msg" -ForegroundColor Green }
function Write-Err($msg)  { Write-Host "[-] $msg" -ForegroundColor Red }

# ------------------------------------------------------------------------------
# 1. Resolve version + tag
# ------------------------------------------------------------------------------
$cmake = Get-Content "CMakeLists.txt" -Raw
if ($cmake -match 'project\(CUERACK VERSION ([0-9]+\.[0-9]+\.[0-9]+)') {
    $version = $Matches[1]
} else {
    Write-Err "Could not read version from CMakeLists.txt"; exit 1
}
$tag = "v$version"
$installer = Join-Path $repoRoot "dist\output\CUERACK-$version-Windows.exe"

Write-Host "=== Releasing CUE RACK $tag (Windows) ===" -ForegroundColor Blue

# ------------------------------------------------------------------------------
# 2. Pre-flight checks
# ------------------------------------------------------------------------------
if (-not (Get-Command gh -ErrorAction SilentlyContinue)) {
    Write-Err "GitHub CLI (gh) not found. winget install GitHub.cli"; exit 1
}

if (git status --porcelain) {
    Write-Err "Working tree is dirty. Commit or stash before releasing."
    git status --short
    exit 1
}

# ------------------------------------------------------------------------------
# 3. Build Release binaries
# ------------------------------------------------------------------------------
Write-Step "Configuring + building Release..."
cmake -B cmake-build-release -DCMAKE_BUILD_TYPE=Release
if ($LASTEXITCODE -ne 0) { Write-Err "CMake configure failed."; exit 1 }
cmake --build cmake-build-release --config Release --target CUERACK_All
if ($LASTEXITCODE -ne 0) { Write-Err "Build failed."; exit 1 }

# ------------------------------------------------------------------------------
# 4. Compile the installer
# ------------------------------------------------------------------------------
Write-Step "Packaging installer..."
& (Join-Path $repoRoot "build_installer.ps1")
if ($LASTEXITCODE -ne 0 -or -not (Test-Path $installer)) {
    Write-Err "Expected installer not found at $installer"; exit 1
}

# ------------------------------------------------------------------------------
# 5. Tag + push (skip if the tag already exists, e.g. macOS released first)
# ------------------------------------------------------------------------------
git rev-parse $tag 2>$null | Out-Null
if ($LASTEXITCODE -ne 0) {
    Write-Step "Tagging $tag and pushing..."
    git tag -a $tag -m "CUE RACK $tag"
    git push origin $tag
} else {
    Write-Step "Tag $tag already exists — reusing it."
}

# ------------------------------------------------------------------------------
# 6. Create the GitHub Release (or attach to an existing one)
# ------------------------------------------------------------------------------
if (-not $Notes) {
    $Notes = "CUE RACK $tag. Download the installer for your platform and run it to update."
}

gh release view $tag --repo $Repo 2>$null | Out-Null
if ($LASTEXITCODE -ne 0) {
    Write-Step "Creating GitHub Release..."
    gh release create $tag $installer --repo $Repo --title "CUE RACK $tag" --notes $Notes
} else {
    Write-Step "Release $tag exists — uploading Windows installer to it..."
    gh release upload $tag $installer --repo $Repo --clobber
}

Write-Ok "Released $tag (Windows)"
Write-Host "    https://github.com/$Repo/releases/tag/$tag" -ForegroundColor Green
Write-Host "    The in-app updater will now offer this version to Windows users." -ForegroundColor Green
