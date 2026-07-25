cmake_minimum_required(VERSION 3.22)

project(CUERACK VERSION 0.1.0)

# Set deployment target to macOS 10.13+
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")

# ------------------------------------------------------------------
# Universal binary — runs natively on Intel (x86_64) and Apple Silicon (arm64).
# ON by default so distributed builds cover both. The x86_64 slice honours the
# 10.13 deployment target above; the arm64 slice is automatically min 11.0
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
        Source/UI/RackPresetManager.cpp
        Source/UI/UpdateChecker.cpp
        Source/UI/VisualizerOrb.cpp)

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
        juce::juce_opengl
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
