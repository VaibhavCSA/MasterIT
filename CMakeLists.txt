cmake_minimum_required(VERSION 3.22)
project(MasterIt VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(APPLE)
  set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "")
endif()

# JUCE: use a local checkout if given (-DMASTERIT_JUCE_PATH=...), else fetch the pinned tag.
set(MASTERIT_JUCE_PATH "" CACHE PATH "Path to a local JUCE checkout")
if(MASTERIT_JUCE_PATH)
  add_subdirectory(${MASTERIT_JUCE_PATH} JUCE)
else()
  include(FetchContent)
  FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
                            GIT_TAG 8.0.15 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(JUCE)
endif()

set(MASTERIT_FORMATS VST3 Standalone)
if(APPLE)
  list(APPEND MASTERIT_FORMATS AU)
endif()

juce_add_plugin(MasterIt
  COMPANY_NAME "FENIX"
  BUNDLE_ID "com.fenix.masterit"
  PLUGIN_MANUFACTURER_CODE Fnix
  PLUGIN_CODE Mstr
  FORMATS ${MASTERIT_FORMATS}
  PRODUCT_NAME "Master It"
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT FALSE
  NEEDS_MIDI_OUTPUT FALSE
  EDITOR_WANTS_KEYBOARD_FOCUS FALSE
  COPY_PLUGIN_AFTER_BUILD FALSE
  VST3_CATEGORIES Fx Mastering
  AU_MAIN_TYPE kAudioUnitType_Effect)

set(MASTERIT_SOURCES
  Source/PluginProcessor.cpp
  Source/dsp/MasterChain.cpp
  Source/meter/LoudnessMeter.cpp
  Source/ref/ReferencePlayer.cpp
  Source/ui/LookAndFeel.cpp
  Source/ui/Views.cpp
  Source/ui/Panels.cpp
  Source/PluginEditor.cpp)

set(MASTERIT_DEFS
  JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0
  JUCE_USE_MP3AUDIOFORMAT=1 JUCE_USE_FLAC=1 JUCE_USE_OGGVORBIS=1
  JUCE_USE_WINDOWS_MEDIA_FORMAT=1 JUCE_DISPLAY_SPLASH_SCREEN=0)

set(MASTERIT_LIBS
  juce::juce_audio_utils juce::juce_audio_processors juce::juce_audio_formats
  juce::juce_dsp juce::juce_gui_basics)

target_sources(MasterIt PRIVATE ${MASTERIT_SOURCES})
target_include_directories(MasterIt PRIVATE Source)
target_compile_definitions(MasterIt PUBLIC ${MASTERIT_DEFS})
target_link_libraries(MasterIt PRIVATE ${MASTERIT_LIBS}
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# ---- Tests: same sources, run as a console app -------------------------------
option(MASTERIT_BUILD_TESTS "Build the test runner" ON)
if(MASTERIT_BUILD_TESTS)
  juce_add_console_app(MasterItTests PRODUCT_NAME "MasterItTests")
  target_sources(MasterItTests PRIVATE Tests/TestMain.cpp ${MASTERIT_SOURCES})
  target_include_directories(MasterItTests PRIVATE Source)
  target_compile_definitions(MasterItTests PRIVATE ${MASTERIT_DEFS} JUCE_MODAL_LOOPS_PERMITTED=1
    JucePlugin_Name="Master It" JucePlugin_VersionString="0.1.0")
  target_link_libraries(MasterItTests PRIVATE ${MASTERIT_LIBS} juce::juce_recommended_config_flags)
endif()
