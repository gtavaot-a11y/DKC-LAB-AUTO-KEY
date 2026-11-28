cmake_minimum_required(VERSION 3.22)
project(DKCLabAutoKey VERSION 1.0.0)
option(DKC_COPY_AFTER_BUILD "Copy plugin to system folder after build" ON)
include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(DKCLabAutoKey
  COMPANY_NAME "DKC Lab"
  PLUGIN_MANUFACTURER_CODE DKCl
  PLUGIN_CODE DkAk
  FORMATS VST3 Standalone
  PRODUCT_NAME "DKC Lab Auto Key"
  IS_SYNTH FALSE NEEDS_MIDI_INPUT FALSE NEEDS_MIDI_OUTPUT TRUE
  COPY_PLUGIN_AFTER_BUILD ${DKC_COPY_AFTER_BUILD})

target_sources(DKCLabAutoKey PRIVATE
  Source/Analyzer.h Source/PluginProcessor.h Source/PluginProcessor.cpp
  Source/PluginEditor.h Source/PluginEditor.cpp)

target_compile_definitions(DKCLabAutoKey PUBLIC
  JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(DKCLabAutoKey
  PRIVATE juce::juce_audio_utils juce::juce_dsp
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
