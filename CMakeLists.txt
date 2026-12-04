cmake_minimum_required(VERSION 3.22)
project(MIDDrum VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE: use a local copy if -DJUCE_LOCAL_PATH=... is given, otherwise download it.
if(JUCE_LOCAL_PATH)
    add_subdirectory(${JUCE_LOCAL_PATH} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.8
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(MIDDrum
    COMPANY_NAME "MikeyIsDead DSP U.K."
    PLUGIN_MANUFACTURER_CODE Mids
    PLUGIN_CODE Mdrm
    FORMATS VST3
    PRODUCT_NAME "MIDDrum"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Instrument Drum
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(MIDDrum PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginProcessor.h
    Source/PluginEditor.cpp
    Source/PluginEditor.h)

target_compile_definitions(MIDDrum PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(MIDDrum
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags)

# Optional headless test of the audio engine + kit files (not needed to use the plugin)
option(MIDDRUM_BUILD_TESTS "Build the engine test" OFF)
if(MIDDRUM_BUILD_TESTS)
    juce_add_console_app(MIDDrumTest PRODUCT_NAME "MIDDrumTest")
    target_sources(MIDDrumTest PRIVATE
        Tests/EngineTest.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)
    target_compile_definitions(MIDDrumTest PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=0 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_include_directories(MIDDrumTest PRIVATE Source)
    target_link_libraries(MIDDrumTest PRIVATE juce::juce_audio_utils juce::juce_recommended_config_flags)
endif()
