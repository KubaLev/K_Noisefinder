cmake_minimum_required(VERSION 3.22)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")      # Windows: nothing else to install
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
# A change of JUCE: while the song plays, a knob the host turns only arrives with the next block of sound. REAPER can close its sound device right after
# playing or rendering (in the background, too), and then nothing arrived any more. With no block for half a second it now goes in directly.
if(JUCE_PATH)
  set(NF_JUCE "${JUCE_PATH}")
else()
  set(NF_JUCE "${juce_SOURCE_DIR}")
endif()
set(NF_F "${NF_JUCE}/modules/juce_audio_plugin_client/juce_audio_plugin_client_VST3.cpp")
file(READ "${NF_F}" NF_S)
foreach(NF_PAIR
      "if (! owner.vst3IsPlaying)|if (owner.nfPlaysOn()) nfLate.startTimer (600)@ else"
      "JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Param)|struct NfLate final : public Timer { explicit NfLate (Param& x) : p (x) {} void timerCallback() override { stopTimer()@ if (! p.owner.nfPlaysOn()) setValueAndNotifyIfChanged (p.param, (float) p.valueNormalized)@ } Param& p@ }@ NfLate nfLate { *this }@ JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Param)"
      "std::atomic<bool> vst3IsPlaying     { false },|std::atomic<uint32> nfLastBlock { 0 }@ bool nfPlaysOn() const { return vst3IsPlaying && Time::getMillisecondCounter() - nfLastBlock.load() <= 500@ } std::atomic<bool> vst3IsPlaying     { false },"
      "juceVST3EditController->vst3IsPlaying = (processContext.state|juceVST3EditController->nfLastBlock = Time::getMillisecondCounter(), juceVST3EditController->vst3IsPlaying = (processContext.state"
      # and: when the drum pads get other names, the host is told to read them again
      "void audioProcessorChanged (AudioProcessor*, const ChangeDetails& details) override|void nfNamesChanged() { if (FUnknownPtr<Vst::IUnitHandler> h (componentHandler)@ h != nullptr) h->notifyProgramListChange ((Vst::ProgramListID) audioProcessor->getProgramParamID(), Vst::kAllProgramInvalid)@ } void audioProcessorChanged (AudioProcessor*, const ChangeDetails& details) override"
      "if (details.programChanged)|if (details.programChanged) nfNamesChanged()@ if (details.programChanged)")
    string(FIND "${NF_PAIR}" "|" NF_N)
    string(SUBSTRING "${NF_PAIR}" 0 ${NF_N} NF_A)
    math(EXPR NF_N "${NF_N} + 1")
    string(SUBSTRING "${NF_PAIR}" ${NF_N} -1 NF_B)
    string(REPLACE "@" ";" NF_B "${NF_B}")
    string(FIND "${NF_S}" "${NF_B}" NF_I)      # done before
    if(NOT NF_I LESS 0)
      continue()
    endif()
    string(FIND "${NF_S}" "${NF_A}" NF_I)
    if(NF_I LESS 0)
      message(FATAL_ERROR "JUCE has changed here: ${NF_A}")
    endif()
    string(REPLACE "${NF_A}" "${NF_B}" NF_S "${NF_S}")
  endforeach()
file(READ "${NF_F}" NF_I)
if(NOT NF_I STREQUAL NF_S)
  file(WRITE "${NF_F}" "${NF_S}")
endif()
set(NF_FORMATS VST3 Standalone)
if(APPLE)
  list(APPEND NF_FORMATS AU)
endif()
juce_add_plugin(K_Noisefinder
  PRODUCT_NAME "K_Noisefinder" COMPANY_NAME "Slavic Uncle" BUNDLE_ID "com.k.noisefinder"
  PLUGIN_MANUFACTURER_CODE Kkkk PLUGIN_CODE Knfd FORMATS ${NF_FORMATS}
  IS_SYNTH TRUE NEEDS_MIDI_INPUT TRUE VST3_CATEGORIES Instrument Sampler AU_MAIN_TYPE kAudioUnitType_MusicDevice
  COPY_PLUGIN_AFTER_BUILD FALSE
  MICROPHONE_PERMISSION_ENABLED TRUE MICROPHONE_PERMISSION_TEXT "To record a sound into K_Noisefinder")
file(GLOB NF_ART Art/*.png Art/birds/*.ogg)
juce_add_binary_data(NfArt SOURCES ${NF_ART})      # the front, and the twelve birds
set_target_properties(NfArt PROPERTIES POSITION_INDEPENDENT_CODE TRUE)
set(NF_SHELL Source/Processor.cpp Source/Editor.cpp Source/Painter.cpp Source/Helper.cpp Source/WindowsSound.cpp)
target_sources(K_Noisefinder PRIVATE ${NF_SHELL} Engine/nf_base.cpp Engine/nf_engine.cpp Engine/fft.c)
target_include_directories(K_Noisefinder PRIVATE Engine Source)
# plain arithmetic, no joined-up multiply and add: the numbers stay those of the REAPER version on every machine
if(MSVC)          # needs clang (cmake -T ClangCL): the translated code uses a clang extension
  if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    message(FATAL_ERROR "Use clang here: cmake -B build -T ClangCL")
  endif()
  set(NF_MATHS "/clang:-O2;/clang:-ffp-contract=off;-w")
else()
  set(NF_MATHS "-O2;-ffp-contract=off;-w")
endif()
set_source_files_properties(Engine/nf_base.cpp Engine/nf_engine.cpp Engine/fft.c PROPERTIES COMPILE_OPTIONS "${NF_MATHS}")
set_source_files_properties(Engine/fft.c PROPERTIES COMPILE_DEFINITIONS WDL_FFT_REALSIZE=8)
target_compile_definitions(K_Noisefinder PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_REPORT_APP_USAGE=0 NF_VERSION="${PROJECT_VERSION}")
target_link_libraries(K_Noisefinder PRIVATE NfArt juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)
if(NOT MSVC)
  target_link_libraries(K_Noisefinder PUBLIC juce::juce_recommended_lto_flags)
endif()

# the plugin's own code without a host, for "checks/K_plugin against original.py"; not part of what anybody gets
option(NF_CHECK "build the check program" OFF)
if(NF_CHECK)
  juce_add_console_app(nf_check PRODUCT_NAME nf_check)
  target_sources(nf_check PRIVATE checks/nf_check.cpp ${NF_SHELL} Engine/nf_base.cpp Engine/nf_engine.cpp Engine/fft.c)
  target_include_directories(nf_check PRIVATE Engine Source)
  target_compile_definitions(nf_check PRIVATE NF_TEST=1 NF_VERSION="${PROJECT_VERSION}" JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(nf_check PRIVATE NfArt juce::juce_audio_utils juce::juce_recommended_config_flags)
endif()
