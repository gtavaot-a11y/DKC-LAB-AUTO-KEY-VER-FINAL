cmake_minimum_required(VERSION 3.22)
project(DKCLabAutoKey VERSION 1.2.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# JUCE is downloaded automatically, or use a local copy with -DJUCE_DIR_LOCAL=/path/to/JUCE
if(JUCE_DIR_LOCAL)
  add_subdirectory(${JUCE_DIR_LOCAL} JUCE)
else()
  include(FetchContent)
  FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 9.0.6 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(JUCE)
endif()

set(DKC_FORMATS VST3)
if(APPLE)
  list(APPEND DKC_FORMATS AU Standalone)
elseif(WIN32)
  list(APPEND DKC_FORMATS Standalone)
endif()

juce_add_plugin(DKCAutoKey
  PRODUCT_NAME "DKC Lab Auto Key"        # ':' is not allowed in file names
  COMPANY_NAME "DKC Lab"
  BUNDLE_ID com.dkclab.autokey
  PLUGIN_MANUFACTURER_CODE Dkcl
  PLUGIN_CODE Akey
  FORMATS ${DKC_FORMATS}
  VST3_CATEGORIES Fx Analyzer
  AU_MAIN_TYPE kAudioUnitType_Effect
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT FALSE
  MICROPHONE_PERMISSION_ENABLED TRUE
  COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(DKCAutoKey PRIVATE
  Source/Analyzer.cpp
  Source/PluginProcessor.cpp
  Source/PluginEditor.cpp)

target_compile_definitions(DKCAutoKey PUBLIC
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0
  JUCE_DISPLAY_SPLASH_SCREEN=0
  JUCE_USE_MP3AUDIOFORMAT=1)

# Linux only ships the VST3, so it skips juce_audio_utils (which needs ALSA)
if(UNIX AND NOT APPLE)
  set(DKC_MODULE juce::juce_audio_processors juce::juce_audio_formats)
else()
  set(DKC_MODULE juce::juce_audio_utils)
endif()

target_link_libraries(DKCAutoKey
  PRIVATE ${DKC_MODULE}
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

option(DKC_BUILD_TESTS "Build the detection test" OFF)
if(DKC_BUILD_TESTS)
  add_executable(AnalyzerTest Source/Analyzer.cpp Tests/test_analyzer.cpp)
  add_executable(PluginTest Tests/test_plugin.cpp)
  target_link_libraries(PluginTest PRIVATE DKCAutoKey)
  target_include_directories(PluginTest PRIVATE $<TARGET_PROPERTY:DKCAutoKey,INCLUDE_DIRECTORIES>)
  target_compile_definitions(PluginTest PRIVATE $<TARGET_PROPERTY:DKCAutoKey,COMPILE_DEFINITIONS>)
endif()
