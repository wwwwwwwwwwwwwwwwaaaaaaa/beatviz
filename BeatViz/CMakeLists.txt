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
set(TAP_SOURCES
  Source/TapProcessor.cpp)

juce_add_plugin(BeatViz
  COMPANY_NAME "Bartek"
  PLUGIN_MANUFACTURER_CODE Bjnk
  PLUGIN_CODE BtVm
  FORMATS VST3 Standalone
  PRODUCT_NAME "BeatViz MIDI"
  IS_SYNTH TRUE
  NEEDS_MIDI_INPUT TRUE
  NEEDS_MIDI_OUTPUT FALSE
  VST3_CATEGORIES Instrument
  COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(BeatViz PRIVATE ${BV_SOURCES} Source/MainEntry.cpp)
target_compile_definitions(BeatViz PUBLIC
  JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(BeatViz PRIVATE
  juce::juce_audio_utils
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)

# ---- BeatViz Tap: the little effect for the Master track ----
juce_add_plugin(BeatVizTap
  COMPANY_NAME "Bartek"
  PLUGIN_MANUFACTURER_CODE Bjnk
  PLUGIN_CODE BtVt
  FORMATS VST3
  PRODUCT_NAME "BeatViz Tap"
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT FALSE
  NEEDS_MIDI_OUTPUT FALSE
  VST3_CATEGORIES Fx Analyzer
  COPY_PLUGIN_AFTER_BUILD FALSE)
target_sources(BeatVizTap PRIVATE ${TAP_SOURCES} Source/TapEntry.cpp)
target_compile_definitions(BeatVizTap PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(BeatVizTap PRIVATE juce::juce_audio_utils
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)

# building BeatViz_VST3 also builds the Tap and copies it next to it, so one download has both
add_dependencies(BeatViz_VST3 BeatVizTap_VST3)
add_custom_command(TARGET BeatViz_VST3 POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory
    "$<GENEX_EVAL:$<TARGET_PROPERTY:BeatVizTap_VST3,JUCE_PLUGIN_ARTEFACT_FILE>>"
    "$<PATH:GET_PARENT_PATH,$<GENEX_EVAL:$<TARGET_PROPERTY:BeatViz_VST3,JUCE_PLUGIN_ARTEFACT_FILE>>>/BeatViz Tap.vst3")

# ---- BeatViz Viewer: a normal window you can capture with OBS; the plugin feeds it ----
juce_add_gui_app(BeatVizViewer
  PRODUCT_NAME "BeatViz Viewer"
  COMPANY_NAME "Bartek")
target_sources(BeatVizViewer PRIVATE Source/ViewerMain.cpp ${BV_SOURCES})
target_compile_definitions(BeatVizViewer PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(BeatVizViewer PRIVATE juce::juce_audio_utils
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
add_dependencies(BeatViz_VST3 BeatVizViewer)
if(APPLE)
  add_custom_command(TARGET BeatViz_VST3 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "$<TARGET_BUNDLE_DIR:BeatVizViewer>"
      "$<PATH:GET_PARENT_PATH,$<GENEX_EVAL:$<TARGET_PROPERTY:BeatViz_VST3,JUCE_PLUGIN_ARTEFACT_FILE>>>/BeatViz Viewer.app")
else()
  add_custom_command(TARGET BeatViz_VST3 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:BeatVizViewer>"
      "$<PATH:GET_PARENT_PATH,$<GENEX_EVAL:$<TARGET_PROPERTY:BeatViz_VST3,JUCE_PLUGIN_ARTEFACT_FILE>>>/")
endif()

option(BEATVIZ_BUILD_TEST "Headless test that renders preview PNGs" OFF)
if(BEATVIZ_BUILD_TEST)
  juce_add_console_app(BeatVizTest PRODUCT_NAME "BeatVizTest")
  target_sources(BeatVizTest PRIVATE Tests/Test.cpp ${BV_SOURCES} ${TAP_SOURCES})
  target_compile_definitions(BeatVizTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    JUCE_STANDALONE_APPLICATION=1)
  target_link_libraries(BeatVizTest PRIVATE juce::juce_audio_utils
    juce::juce_recommended_config_flags)
endif()
