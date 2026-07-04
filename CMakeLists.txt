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
# JUCE — local clone
# Override with -DCUERACK_JUCE_PATH=/path/to/JUCE if it ever moves.
# ------------------------------------------------------------------
set(CUERACK_JUCE_PATH "/Users/jerryvolpe/Documents/JUCE" CACHE PATH "Path to local JUCE clone")

if(NOT EXISTS "${CUERACK_JUCE_PATH}/CMakeLists.txt")
    message(FATAL_ERROR
        "JUCE not found at '${CUERACK_JUCE_PATH}'. "
        "Set CUERACK_JUCE_PATH to your JUCE clone (CLion: Settings > Build > CMake > CMake options).")
endif()

add_subdirectory("${CUERACK_JUCE_PATH}" juce-build)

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
    COPY_PLUGIN_AFTER_BUILD TRUE
    FORMATS AU VST3 Standalone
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
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_opengl
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
