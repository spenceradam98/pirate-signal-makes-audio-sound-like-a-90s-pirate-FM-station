cmake_minimum_required(VERSION 3.22)

# macOS 11 (Big Sur) on Intel is the minimum; build universal (x86_64 + arm64) on CI.
# No -march flags anywhere: the DSP is scalar C++ and runs on any x86-64 (no AVX2 needed).
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
if(APPLE AND NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "x86_64;arm64" CACHE STRING "macOS architectures")
endif()
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")  # static CRT: no VC++ redist needed
endif()
project(PirateSignal VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ---- Core engine (no JUCE dependency, unit-testable) ----
add_library(piratesignal_engine STATIC Source/engine/Engine.cpp Source/engine/Presets.cpp)
target_include_directories(piratesignal_engine PUBLIC Source/engine)
set_target_properties(piratesignal_engine PROPERTIES POSITION_INDEPENDENT_CODE ON)

option(PIRATESIGNAL_BUILD_TESTS "Build engine tests" ON)
if(PIRATESIGNAL_BUILD_TESTS)
    add_executable(piratesignal_tests tests/EngineTests.cpp)
    target_link_libraries(piratesignal_tests PRIVATE piratesignal_engine)
    enable_testing()
    add_test(NAME engine COMMAND piratesignal_tests)
endif()

option(PIRATESIGNAL_BUILD_PLUGIN "Build the JUCE plugin" ON)
if(NOT PIRATESIGNAL_BUILD_PLUGIN)
    return()
endif()

# ---- JUCE ----
set(JUCE_DIR "" CACHE PATH "Path to a local JUCE checkout (optional)")
if(JUCE_DIR)
    add_subdirectory(${JUCE_DIR} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

set(PIRATESIGNAL_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND PIRATESIGNAL_FORMATS AU)
endif()

juce_add_plugin(PirateSignal
    COMPANY_NAME "Pirate Signal Audio"
    PLUGIN_MANUFACTURER_CODE Prsg
    PLUGIN_CODE Psg1
    FORMATS ${PIRATESIGNAL_FORMATS}
    PRODUCT_NAME "Pirate Signal"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Distortion Modulation
    AU_MAIN_TYPE kAudioUnitType_Effect)

set(PIRATESIGNAL_PLUGIN_SOURCES
    Source/plugin/PluginProcessor.cpp
    Source/plugin/PluginEditor.cpp
    Source/plugin/Themes.cpp)

target_sources(PirateSignal PRIVATE ${PIRATESIGNAL_PLUGIN_SOURCES})

target_compile_definitions(PirateSignal PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(PirateSignal
    PRIVATE
        piratesignal_engine
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ---- optional: UI screenshots for the docs (run under xvfb-run on a headless Linux box) ----
option(PIRATESIGNAL_BUILD_SNAPSHOTS "Build the UI screenshot tool" OFF)
if(PIRATESIGNAL_BUILD_SNAPSHOTS)
    juce_add_console_app(piratesignal_snapshots PRODUCT_NAME "Pirate Signal Snapshots")
    target_sources(piratesignal_snapshots PRIVATE tools/Snapshots.cpp ${PIRATESIGNAL_PLUGIN_SOURCES})
    target_compile_definitions(piratesignal_snapshots PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="Pirate Signal"
        JUCE_STANDALONE_APPLICATION=1)
    target_link_libraries(piratesignal_snapshots PRIVATE piratesignal_engine juce::juce_audio_utils juce::juce_recommended_config_flags)
endif()
