cmake_minimum_required(VERSION 3.22)

# ------------------------------------------------------------------
# Minimum macOS. This MUST be set before project(): project() creates the
# cache entry itself, and a plain set(... CACHE ...) never overwrites an entry
# that already exists. Sitting below project() is how this silently became
# "whatever macOS the build machine happens to run" - v2.0.0 shipped stamped
# minos 26.0 and would not launch on anything older.
#
# 13.1 is the floor the installed SDK supports (SDKSettings.plist ->
# MinimumDeploymentTarget); going lower needs an older SDK alongside Xcode.
# arm64 slices are always 11.0 or newer whatever this says.
#
# FORCE only when empty, so an explicit -DCMAKE_OSX_DEPLOYMENT_TARGET=... still
# wins and build trees carrying the old empty cache entry repair themselves.
# ------------------------------------------------------------------
if(NOT CMAKE_OSX_DEPLOYMENT_TARGET)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "13.1" CACHE STRING "Minimum macOS version" FORCE)
endif()

project(CUERACK VERSION 2.0.1)

# ------------------------------------------------------------------
# Universal binary — runs natively on Intel (x86_64) and Apple Silicon (arm64).
# ON by default so distributed builds cover both. Both slices honour the
# deployment target set above, and arm64 never goes below 11.0 regardless
# (all Apple Silicon Macs run 11.0+), so no compatibility is lost.
# Faster single-arch dev builds:  -DCUERACK_UNIVERSAL=OFF
# JUCE is pulled in via add_subdirectory below, so it inherits these arches.
# ------------------------------------------------------------------
option(CUERACK_UNIVERSAL "Build a universal (x86_64 + arm64) binary" ON)
if(APPLE AND CUERACK_UNIVERSAL)
    set(CMAKE_OSX_ARCHITECTURES "x86_64;arm64" CACHE STRING "macOS build architectures" FORCE)
    message(STATUS "CUERACK: building universal binary (x86_64;arm64)")
endif()

# ------------------------------------------------------------------
# JUCE
# Two ways to supply JUCE, tried in order:
#   1. A local clone via CUERACK_JUCE_PATH (CMake cache var or environment
#      variable). Fastest if you already have JUCE checked out.
#   2. Otherwise CMake downloads a pinned JUCE release automatically
#      (FetchContent) — no manual setup, works the same on every machine.
#
# Pin the auto-download version with CUERACK_JUCE_VERSION (a JUCE git tag).
# ------------------------------------------------------------------
set(CUERACK_JUCE_VERSION "8.0.4" CACHE STRING "JUCE git tag to fetch when no local clone is found")

# An explicit -DCUERACK_JUCE_PATH or the CUERACK_JUCE_PATH environment variable
# wins; otherwise fall back to a per-OS default (which is allowed to not exist —
# we then fetch JUCE below).
if(NOT CUERACK_JUCE_PATH AND DEFINED ENV{CUERACK_JUCE_PATH})
    set(CUERACK_JUCE_PATH "$ENV{CUERACK_JUCE_PATH}" CACHE PATH "Path to local JUCE clone" FORCE)
elseif(NOT DEFINED CUERACK_JUCE_PATH)
    if(WIN32)
        set(_cuerack_juce_default "C:/JUCE")
    elseif(APPLE)
        set(_cuerack_juce_default "/Users/jerryvolpe/Documents/JUCE")
    else()
        set(_cuerack_juce_default "$ENV{HOME}/JUCE")
    endif()
    set(CUERACK_JUCE_PATH "${_cuerack_juce_default}" CACHE PATH "Path to local JUCE clone")
endif()

if(EXISTS "${CUERACK_JUCE_PATH}/CMakeLists.txt")
    message(STATUS "CUERACK: using local JUCE at ${CUERACK_JUCE_PATH}")
    add_subdirectory("${CUERACK_JUCE_PATH}" juce-build)
else()
    message(STATUS "CUERACK: no local JUCE at '${CUERACK_JUCE_PATH}' — "
                   "fetching JUCE ${CUERACK_JUCE_VERSION} via FetchContent.")
    include(FetchContent)
    FetchContent_Declare(juce
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        "${CUERACK_JUCE_VERSION}"
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(juce)
endif()

# ------------------------------------------------------------------
# Plugin formats are OS-dependent: AU only exists on macOS, so build
# VST3 + Standalone everywhere and add AU on Apple platforms.
# ------------------------------------------------------------------
set(CUERACK_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND CUERACK_FORMATS AU)
endif()

# ------------------------------------------------------------------
# Plugin copy option
# On Windows, we default to OFF to avoid permission errors when not running as Admin.
# On macOS, the default destination is user-writable (~/Library/Audio/Plug-Ins), so we default to ON.
# ------------------------------------------------------------------
if(WIN32)
    option(CUERACK_COPY_AFTER_BUILD "Copy plugins to system plugin directory after building" OFF)
else()
    option(CUERACK_COPY_AFTER_BUILD "Copy plugins to system plugin directory after building" ON)
endif()

# ------------------------------------------------------------------
# Plugin target
# ------------------------------------------------------------------
juce_add_plugin(CUERACK
    COMPANY_NAME "CUE"
    PLUGIN_MANUFACTURER_CODE CueQ
    PLUGIN_CODE Crck
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD ${CUERACK_COPY_AFTER_BUILD}
    FORMATS ${CUERACK_FORMATS}
    PRODUCT_NAME "CUE RACK")

target_sources(CUERACK
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/UI/CueLookAndFeel.cpp
        Source/UI/ModulePanel.cpp
        Source/UI/RackToolbar.cpp
        Source/UI/UpdateChecker.cpp
        Source/UI/VisualizerOrb.cpp)

# The real CUE wordmark, shared with the other CUE products, drawn in the
# editor header. Only embed what is actually used: an unread asset here is what
# let the header drift into hand-drawing its own approximation of the logo.
juce_add_binary_data(CueRackBinaryAssets
    NAMESPACE CueRackBinaryData
    SOURCES
        Source/Assets/cue_logo.svg)

target_include_directories(CUERACK PRIVATE Source)

# ------------------------------------------------------------------
# In-app updater configuration.
# CUERACK_VERSION is single-sourced from project(VERSION ...) above, so a
# version bump in one place flows to the binary, the installer, and the
# GitHub release the updater checks against.
# ------------------------------------------------------------------
target_compile_definitions(CUERACK
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        CUERACK_VERSION="${PROJECT_VERSION}"
        CUERACK_GH_OWNER="cuevst-cmd"
        CUERACK_GH_REPO="CUERACK2")

target_link_libraries(CUERACK
    PRIVATE
        CueRackBinaryAssets
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_gui_extra
        juce::juce_opengl
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Optional fixed-signal DSP regression harness. Kept out of normal plugin
# builds, but available to CLion/CI with -DCUERACK_BUILD_DSP_TESTS=ON.
option(CUERACK_BUILD_DSP_TESTS "Build the offline dynamics regression harness" OFF)
if(CUERACK_BUILD_DSP_TESTS)
    include(CTest)
    juce_add_console_app(CUERACK_DynamicsTests PRODUCT_NAME "CUE RACK Dynamics Tests")
    target_sources(CUERACK_DynamicsTests PRIVATE Source/DSP/tests/DynamicsTests.cpp)
    target_include_directories(CUERACK_DynamicsTests PRIVATE Source)
    target_compile_definitions(CUERACK_DynamicsTests PRIVATE JUCE_USE_CURL=0)
    target_link_libraries(CUERACK_DynamicsTests
        PRIVATE
            juce::juce_audio_basics
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
    add_test(NAME CUERACK_DynamicsTests COMMAND CUERACK_DynamicsTests)

    # BS.1770 / EBU Tech 3341 verification for the master meter. A 1 kHz sine
    # at -23 dBFS must read -23.0 LUFS; any error in the K-weighting
    # coefficients or the channel summing shows up as a direct offset.
    juce_add_console_app(CUERACK_MeterTests PRODUCT_NAME "CUE RACK Meter Tests")
    target_sources(CUERACK_MeterTests PRIVATE Source/DSP/tests/MeterTests.cpp)
    target_include_directories(CUERACK_MeterTests PRIVATE Source)
    target_compile_definitions(CUERACK_MeterTests PRIVATE JUCE_USE_CURL=0)
    target_link_libraries(CUERACK_MeterTests
        PRIVATE
            juce::juce_audio_basics
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
    add_test(NAME CUERACK_MeterTests COMMAND CUERACK_MeterTests)

    # Audio-quality properties of the colour, time and filter modules:
    # waveshaper aliasing floors, sample-rate-independent DC blockers,
    # interpolator loss in the tape/halftime readers, parallel-path (MIX)
    # alignment, and honest constant latency across every module bypass.
    juce_add_console_app(CUERACK_QualityTests PRODUCT_NAME "CUE RACK Quality Tests")
    target_sources(CUERACK_QualityTests PRIVATE Source/DSP/tests/QualityTests.cpp)
    target_include_directories(CUERACK_QualityTests PRIVATE Source)
    target_compile_definitions(CUERACK_QualityTests PRIVATE JUCE_USE_CURL=0)
    target_link_libraries(CUERACK_QualityTests
        PRIVATE
            juce::juce_audio_basics
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
    add_test(NAME CUERACK_QualityTests COMMAND CUERACK_QualityTests)
endif()

# JUCE's VST3 helper writes moduleinfo.json after the bundle's initial ad-hoc
# signature. Re-seal the completed bundle so macOS hosts do not reject it, then
# refresh the optional installed copy with the valid final bundle.
if(APPLE)
    add_custom_command(TARGET CUERACK_VST3 POST_BUILD
        COMMAND /usr/bin/codesign --force --deep --sign - "$<TARGET_BUNDLE_DIR:CUERACK_VST3>"
        COMMENT "Re-signing completed CUE RACK VST3 bundle")

    if(CUERACK_COPY_AFTER_BUILD)
        add_custom_command(TARGET CUERACK_VST3 POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_directory
                    "$<TARGET_BUNDLE_DIR:CUERACK_VST3>"
                    "$ENV{HOME}/Library/Audio/Plug-Ins/VST3/CUE RACK.vst3"
            COMMENT "Refreshing installed CUE RACK VST3 after final signing")
    endif()
endif()
