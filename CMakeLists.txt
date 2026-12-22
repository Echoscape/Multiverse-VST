cmake_minimum_required(VERSION 3.22)
project(Multiverse VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE 8: either drop JUCE into ./JUCE or let CMake fetch it.
include(FetchContent)
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt)
    add_subdirectory(JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4)
    FetchContent_MakeAvailable(JUCE)
endif()

option(MULTIVERSE_MPC "Build for MPC standalone (aarch64 Linux)" OFF)

if(MULTIVERSE_MPC)
    # MPC standalone hardware runs ARM64 Linux. Use with -DCMAKE_TOOLCHAIN_FILE=cmake/mpc-aarch64.cmake,
    # or point Akai's MPC plugin SDK project at Source/ (see README).
    set(MV_FORMATS VST3 LV2)
else()
    set(MV_FORMATS VST3 AU Standalone)
endif()

juce_add_plugin(Multiverse
    COMPANY_NAME "ECHOSCAPE"
    COMPANY_WEBSITE "https://www.thumpermusic.us/"
    BUNDLE_ID com.echoscape.multiverse
    PLUGIN_MANUFACTURER_CODE Echo
    PLUGIN_CODE Mvrs
    PRODUCT_NAME "Multiverse"
    FORMATS ${MV_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    LV2URI "https://www.thumpermusic.us/plugins/multiverse"
    VST3_CATEGORIES Fx)

juce_generate_juce_header(Multiverse)

target_sources(Multiverse PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_include_directories(Multiverse PRIVATE Source Source/dsp)

target_compile_definitions(Multiverse PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Multiverse
    PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# CLAP format via clap-juce-extensions (desktop builds only)
option(MULTIVERSE_CLAP "Also build a CLAP plugin" ON)
if(MULTIVERSE_CLAP AND NOT MULTIVERSE_MPC)
    FetchContent_Declare(clap-juce-extensions
        GIT_REPOSITORY https://github.com/free-audio/clap-juce-extensions.git
        GIT_TAG main
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(clap-juce-extensions)
    clap_juce_extensions_plugin(TARGET Multiverse
        CLAP_ID "com.echoscape.multiverse"
        CLAP_FEATURES audio-effect multi-effects distortion delay reverb)
endif()

# Headless DSP test (no JUCE needed): renders every effect and imports ZDL/ZD2 files.
add_executable(multiverse_engine_test tests/engine_test.cpp)
target_include_directories(multiverse_engine_test PRIVATE Source/dsp)
