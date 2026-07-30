
<#
==============================================================================
 CUE RACK — Windows Installer Build Script  (mirrors build_pkg.sh on macOS)
==============================================================================
 Compiles the Inno Setup installer from already-built Release artefacts.

 PREREQUISITES:
   1. Release binaries built:
        cmake -B cmake-build-release -DCMAKE_BUILD_TYPE=Release
        cmake --build cmake-build-release --config Release --target CUERACK_All
   2. Inno Setup 6 installed (https://jrsoftware.org/isdl.php). ISCC.exe must be
      on PATH, or set -IsccPath.

 USAGE:
   pwsh ./build_installer.ps1
   pwsh ./build_installer.ps1 -IsccPath "C:\Program Files (x86)\Inno Setup 6\ISCC.exe"

 Windows code signing (optional) is not automated here; sign the resulting .exe
 with signtool if you have a certificate.
==============================================================================
#>
[CmdletBinding()]
param(
    [string]$IsccPath   = "ISCC.exe",
    [string]$BuildDir   = "cmake-build-release",
    [string]$Configuration = "Release"
)

$ErrorActionPreference = "Stop"
$repoRoot = $PSScriptRoot
Set-Location $repoRoot

function Write-Step($msg) { Write-Host "[*] $msg" -ForegroundColor Blue }
function Write-Ok($msg)   { Write-Host "[+] $msg" -ForegroundColor Green }
function Write-Err($msg)  { Write-Host "[-] $msg" -ForegroundColor Red }

# ------------------------------------------------------------------------------
# 1. Read version from CMakeLists.txt (single source of truth)
# ------------------------------------------------------------------------------
$cmake = Get-Content "CMakeLists.txt" -Raw
if ($cmake -match 'project\(CUERACK VERSION ([0-9]+\.[0-9]+\.[0-9]+)') {
    $version = $Matches[1]
} else {
    Write-Err "Could not read version from CMakeLists.txt"
    exit 1
}
Write-Step "Building installer for CUE RACK $version"

# ------------------------------------------------------------------------------
# 2. Verify artefacts exist
# ------------------------------------------------------------------------------
$artefacts = Join-Path $repoRoot "$BuildDir\CUERACK_artefacts\$Configuration"
$vst3 = Join-Path $artefacts "VST3\CUE RACK.vst3"
$app  = Join-Path $artefacts "Standalone\CUE RACK.exe"

$vst3Exists = Test-Path $vst3
$appExists  = Test-Path $app

if (-not $vst3Exists -and -not $appExists) {
    Write-Err "No artefacts found at $artefacts. Build the VST3 or Standalone target in Release configuration first."
    exit 1
}

if ($vst3Exists) { Write-Ok "Found VST3 artefact." }
if ($appExists)  { Write-Ok "Found Standalone artefact." }

# ------------------------------------------------------------------------------
# 3. Resolve the Inno Setup compiler
# ------------------------------------------------------------------------------
$iscc = Get-Command $IsccPath -ErrorAction SilentlyContinue
if (-not $iscc) {
    foreach ($p in @(
        "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe",
        "${env:ProgramFiles}\Inno Setup 6\ISCC.exe",
        "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe")) {
        if (Test-Path $p) { $iscc = $p; break }
    }
} else {
    $iscc = $iscc.Source
}
if (-not $iscc) {
    Write-Err "Inno Setup compiler (ISCC.exe) not found. Install Inno Setup 6 or pass -IsccPath."
    exit 1
}
Write-Step "Using ISCC: $iscc"

# ------------------------------------------------------------------------------
# 4. Compile the installer
# ------------------------------------------------------------------------------
New-Item -ItemType Directory -Force -Path (Join-Path $repoRoot "dist\output") | Out-Null

& $iscc `
    "/DAppVersion=$version" `
    "/DArtefactsDir=$artefacts" `
    (Join-Path $repoRoot "installer\CUERACK.iss")

if ($LASTEXITCODE -ne 0) { Write-Err "Inno Setup compilation failed."; exit 1 }

$out = Join-Path $repoRoot "dist\output\CUERACK-$version-Windows.exe"
if (Test-Path $out) {
    Write-Ok "Installer created: $out"
} else {
    Write-Err "Expected installer not found at $out"
    exit 1
}
