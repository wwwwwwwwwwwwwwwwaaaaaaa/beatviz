cmake_minimum_required(VERSION 3.22)
project(BeatViz VERSION 1.0.0)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
if(DEFINED JUCE_LOCAL_PATH)
  add_subdirectory(${JUCE_LOCAL_PATH} juce-build)
else()
  FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.6
    GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(JUCE)
endif()

set(BV_SOURCES
  Source/PluginProcessor.cpp
  Source/PluginEditor.cpp)

juce_add_plugin(BeatViz
  COMPANY_NAME "Bartek"
  PLUGIN_MANUFACTURER_CODE Bjnk
  PLUGIN_CODE BtVz
  FORMATS VST3 Standalone
  PRODUCT_NAME "BeatViz"
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT FALSE
  NEEDS_MIDI_OUTPUT FALSE
  VST3_CATEGORIES Fx Analyzer
  COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(BeatViz PRIVATE ${BV_SOURCES})
target_compile_definitions(BeatViz PUBLIC
  JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(BeatViz PRIVATE
  juce::juce_audio_utils juce::juce_dsp
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)

option(BEATVIZ_BUILD_TEST "Headless test that renders preview PNGs" OFF)
if(BEATVIZ_BUILD_TEST)
  juce_add_console_app(BeatVizTest PRODUCT_NAME "BeatVizTest")
  target_sources(BeatVizTest PRIVATE Tests/Test.cpp ${BV_SOURCES})
  target_compile_definitions(BeatVizTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    JUCE_STANDALONE_APPLICATION=1)
  target_link_libraries(BeatVizTest PRIVATE juce::juce_audio_utils juce::juce_dsp
    juce::juce_recommended_config_flags)
endif()
