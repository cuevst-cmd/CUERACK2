<#
==============================================================================
 CUE RACK — Windows Build & Packaging Script (mirrors build.sh on macOS)
==============================================================================
 Usage:
   .\build.ps1               Build Release binaries (VST3 + Standalone)
   .\build.ps1 -Package      Build Release binaries and compile Inno Setup installer
   .\build.ps1 -Tests        Run DSP, meter, and audio quality unit test harnesses
   .\build.ps1 -Clean        Clean build tree before building
   .\build.ps1 -Fast         Incremental fast build
==============================================================================
#>
[CmdletBinding()]
param(
    [switch]$Package,
    [switch]$Tests,
    [switch]$Clean,
    [switch]$Fast,
    [string]$Configuration = "Release"
)

$ErrorActionPreference = "Stop"
$repoRoot = $PSScriptRoot
Set-Location $repoRoot

function Write-Step($msg) { Write-Host "[*] $msg" -ForegroundColor Blue }
function Write-Ok($msg)   { Write-Host "[+] $msg" -ForegroundColor Green }
function Write-Err($msg)  { Write-Host "[-] $msg" -ForegroundColor Red }
function Write-Warn($msg) { Write-Host "[!] $msg" -ForegroundColor Yellow }

# ------------------------------------------------------------------------------
# 1. Environment & Toolchain Discovery
# ------------------------------------------------------------------------------
Write-Step "Checking build environment..."

# Find CMake
$cmakeCmd = Get-Command cmake -ErrorAction SilentlyContinue
if ($cmakeCmd) {
    $cmakePath = $cmakeCmd.Source
} else {
    $cmakePath = $null
    $cmakeCandidates = @(
        "C:\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe",
        "${env:ProgramFiles}\CMake\bin\cmake.exe",
        "${env:ProgramFiles(x86)}\CMake\bin\cmake.exe",
        "${env:LOCALAPPDATA}\Programs\CMake\bin\cmake.exe"
    )
    foreach ($cand in $cmakeCandidates) {
        if (Test-Path $cand) {
            $cmakePath = $cand
            $cmakeDir = Split-Path -Parent $cand
            $env:PATH = "$cmakeDir;$env:PATH"
            break
        }
    }
}

# Find Ninja
$ninjaCmd = Get-Command ninja -ErrorAction SilentlyContinue
if ($ninjaCmd) {
    $ninjaPath = $ninjaCmd.Source
} else {
    $ninjaPath = $null
    $ninjaCandidates = @(
        "C:\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe",
        "${env:ProgramFiles}\Ninja\ninja.exe"
    )
    foreach ($cand in $ninjaCandidates) {
        if (Test-Path $cand) {
            $ninjaPath = $cand
            $ninjaDir = Split-Path -Parent $cand
            $env:PATH = "$ninjaDir;$env:PATH"
            break
        }
    }
}

# Check for MSVC compiler (cl.exe); initialize via vcvars if not in PATH
if (-not (Get-Command cl -ErrorAction SilentlyContinue)) {
    $vcvars = $null
    $arch = if ($env:PROCESSOR_ARCHITECTURE -eq "ARM64") { "vcvarsarm64_amd64.bat" } else { "vcvars64.bat" }
    
    $vcvarsCandidates = @(
        "C:\BuildTools\VC\Auxiliary\Build\$arch",
        "C:\BuildTools\VC\Auxiliary\Build\vcvars64.bat",
        "${env:ProgramFiles}\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\$arch",
        "${env:ProgramFiles}\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\$arch",
        "${env:ProgramFiles}\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\$arch",
        "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\$arch"
    )
    
    foreach ($v in $vcvarsCandidates) {
        if (Test-Path $v) { $vcvars = $v; break }
    }
    
    if ($vcvars) {
        Write-Step "Initializing MSVC environment using $vcvars..."
        $tempBatch = Join-Path $env:TEMP "cuerack_vcvars_init.bat"
        $dumpFile  = Join-Path $env:TEMP "cuerack_vcvars_env.txt"
        $batchContent = "@echo off`r`ncall `"$vcvars`"`r`nset > `"$dumpFile`""
        Set-Content -Path $tempBatch -Value $batchContent
        & cmd.exe /c $tempBatch
        if (Test-Path $dumpFile) {
            Get-Content $dumpFile | ForEach-Object {
                if ($_ -match '^(.*?)=(.*)$') {
                    [System.Environment]::SetEnvironmentVariable($Matches[1], $Matches[2], "Process")
                }
            }
            Remove-Item $dumpFile -Force -ErrorAction SilentlyContinue
        }
        Remove-Item $tempBatch -Force -ErrorAction SilentlyContinue
    }
}

# ------------------------------------------------------------------------------
# 2. Configure CMake
# ------------------------------------------------------------------------------
$buildDir = "cmake-build-release"

if ($Clean -and (Test-Path $buildDir)) {
    Write-Step "Cleaning build directory: $buildDir"
    Remove-Item -Recurse -Force $buildDir
}

$generator = if (Get-Command ninja -ErrorAction SilentlyContinue) { "Ninja" } else { "Visual Studio 17 2022" }
Write-Step "Configuring CMake (Generator: $generator, Config: $Configuration)..."

$cmakeArgs = @("-B", $buildDir, "-G", $generator, "-DCMAKE_BUILD_TYPE=$Configuration")
if ($Tests) {
    $cmakeArgs += "-DCUERACK_BUILD_DSP_TESTS=ON"
}

& cmake @cmakeArgs
if ($LASTEXITCODE -ne 0) { Write-Err "CMake configuration failed."; exit 1 }

# ------------------------------------------------------------------------------
# 3. Optional DSP / Quality / Meter Tests
# ------------------------------------------------------------------------------
if ($Tests) {
    Write-Step "Building test harnesses..."
    & cmake --build $buildDir --config $Configuration --target CUERACK_DynamicsTests CUERACK_MeterTests CUERACK_QualityTests
    if ($LASTEXITCODE -ne 0) { Write-Err "Building tests failed."; exit 1 }

    Write-Step "Running test harnesses..."
    & (Join-Path $buildDir "CUERACK_DynamicsTests_artefacts\$Configuration\CUERACK Dynamics Tests.exe")
    & (Join-Path $buildDir "CUERACK_MeterTests_artefacts\$Configuration\CUERACK Meter Tests.exe")
    & (Join-Path $buildDir "CUERACK_QualityTests_artefacts\$Configuration\CUERACK Quality Tests.exe")
}

# ------------------------------------------------------------------------------
# 4. Build Release Target
# ------------------------------------------------------------------------------
Write-Step "Building CUE RACK ($Configuration)..."
& cmake --build $buildDir --config $Configuration --target CUERACK_All
if ($LASTEXITCODE -ne 0) { Write-Err "Build failed."; exit 1 }

# Verify outputs
$artefacts = Join-Path $repoRoot "$buildDir\CUERACK_artefacts\$Configuration"
$vst3 = Join-Path $artefacts "VST3\CUE RACK.vst3"
$app  = Join-Path $artefacts "Standalone\CUE RACK.exe"

if (Test-Path $vst3) { Write-Ok "Built VST3: $vst3" }
if (Test-Path $app)  { Write-Ok "Built Standalone: $app" }

# ------------------------------------------------------------------------------
# 5. Optional Packaging
# ------------------------------------------------------------------------------
if ($Package) {
    Write-Step "Building Windows Installer package..."
    & (Join-Path $repoRoot "build_installer.ps1") -BuildDir $buildDir -Configuration $Configuration
    if ($LASTEXITCODE -ne 0) { Write-Err "Installer packaging failed."; exit 1 }
}

Write-Ok "Build complete."
