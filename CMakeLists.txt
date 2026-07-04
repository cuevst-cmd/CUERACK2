cmake_minimum_required(VERSION 3.22)

project(CUERACK VERSION 0.1.0)

# macOS: deployment target 11+ (ignored on other platforms).
if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
endif()

# ------------------------------------------------------------------
# JUCE — local clone
# Override with -DCUERACK_JUCE_PATH=/path/to/JUCE if it ever moves.
# A per-OS default is chosen below; the CUERACK_JUCE_PATH environment
# variable (if set) takes precedence so machines can share one config.
# ------------------------------------------------------------------
if(DEFINED ENV{CUERACK_JUCE_PATH})
    set(_cuerack_juce_default "$ENV{CUERACK_JUCE_PATH}")
elseif(WIN32)
    set(_cuerack_juce_default "C:/JUCE")
elseif(APPLE)
    set(_cuerack_juce_default "/Users/jerryvolpe/Documents/JUCE")
else()
    set(_cuerack_juce_default "$ENV{HOME}/JUCE")
endif()

set(CUERACK_JUCE_PATH "${_cuerack_juce_default}" CACHE PATH "Path to local JUCE clone")

if(NOT EXISTS "${CUERACK_JUCE_PATH}/CMakeLists.txt")
    message(FATAL_ERROR
        "JUCE not found at '${CUERACK_JUCE_PATH}'. "
        "Set CUERACK_JUCE_PATH to your JUCE clone — pass -DCUERACK_JUCE_PATH=... "
        "on the CMake command line, set the CUERACK_JUCE_PATH environment variable, "
        "or (CLion) Settings > Build > CMake > CMake options.")
endif()

add_subdirectory("${CUERACK_JUCE_PATH}" juce-build)

# ------------------------------------------------------------------
# Plugin formats are OS-dependent: AU only exists on macOS, so build
# VST3 + Standalone everywhere and add AU on Apple platforms.
# ------------------------------------------------------------------
set(CUERACK_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND CUERACK_FORMATS AU)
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
    COPY_PLUGIN_AFTER_BUILD TRUE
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
