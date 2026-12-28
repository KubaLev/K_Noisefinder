cmake_minimum_required(VERSION 3.22)
# these two only count before project()
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
project(K_Noisefinder VERSION 1.0.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
if(JUCE_PATH)
  add_subdirectory(${JUCE_PATH} JUCE)
else()
  include(FetchContent)
  FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 9.0.7 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(JUCE)
endif()
set(NF_FORMATS VST3 Standalone)
if(APPLE)
  list(APPEND NF_FORMATS AU)
endif()
juce_add_plugin(K_Noisefinder
  PRODUCT_NAME "K_Noisefinder" COMPANY_NAME "K_" BUNDLE_ID "com.k.noisefinder"
  PLUGIN_MANUFACTURER_CODE Kkkk PLUGIN_CODE Knfd FORMATS ${NF_FORMATS}
  IS_SYNTH TRUE NEEDS_MIDI_INPUT TRUE VST3_CATEGORIES Instrument Sampler AU_MAIN_TYPE kAudioUnitType_MusicDevice
  COPY_PLUGIN_AFTER_BUILD FALSE)
target_sources(K_Noisefinder PRIVATE Source/Processor.cpp Source/Editor.cpp Engine/nf_base.cpp Engine/nf_engine.cpp Engine/fft.c)
target_include_directories(K_Noisefinder PRIVATE Engine Source)
# plain arithmetic, no joined-up multiply and add: the numbers stay those of the REAPER version on every machine
set_source_files_properties(Engine/nf_base.cpp Engine/nf_engine.cpp Engine/fft.c PROPERTIES COMPILE_OPTIONS "-O2;-ffp-contract=off;-w")
set_source_files_properties(Engine/fft.c PROPERTIES COMPILE_DEFINITIONS WDL_FFT_REALSIZE=8)
target_compile_definitions(K_Noisefinder PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_REPORT_APP_USAGE=0)
target_link_libraries(K_Noisefinder PRIVATE juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)

# the plugin's own code without a host, for "checks/K_plugin against original.py"; not part of what anybody gets
option(NF_CHECK "build the check program" OFF)
if(NF_CHECK)
  juce_add_console_app(nf_check PRODUCT_NAME nf_check)
  target_sources(nf_check PRIVATE checks/nf_check.cpp Source/Processor.cpp Source/Editor.cpp Engine/nf_base.cpp Engine/nf_engine.cpp Engine/fft.c)
  target_include_directories(nf_check PRIVATE Engine Source)
  target_compile_definitions(nf_check PRIVATE NF_TEST=1 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(nf_check PRIVATE juce::juce_audio_utils juce::juce_recommended_config_flags)
endif()
