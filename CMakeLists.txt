cmake_minimum_required(VERSION 3.22)
project(DRUMLAB VERSION 1.2.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Release por defecto (el entrenamiento de la red y el DSP necesitan optimizacion)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(DRUMLAB
    COMPANY_NAME "TapeLab"
    PLUGIN_MANUFACTURER_CODE Tlab
    PLUGIN_CODE Drlb
    FORMATS VST3
    PRODUCT_NAME "DRUMLAB"
    VERSION 1.2.0
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Instrument Drum
    COPY_PLUGIN_AFTER_BUILD FALSE)

juce_generate_juce_header(DRUMLAB)

target_sources(DRUMLAB PRIVATE
    Source/SampleBank.cpp
    Source/KitSynth.cpp
    Source/DrumEngine.cpp
    Source/MasterChain.cpp
    Source/DrumBrain.cpp
    Source/ChatEngine.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Profile.cpp
    Source/IntroOverlay.cpp
    Source/PartFx.cpp
    Source/FxRack.cpp
    Source/FillEngine.cpp
    Source/SongAnalyzer.cpp
    Source/TabbieKit.cpp
    Source/DrumMidi.cpp
    Source/EditorTabs.cpp)

# JUCE_USE_MP3AUDIOFORMAT=1 permite arrastrar archivos .mp3
target_compile_definitions(DRUMLAB PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_PLUGINHOST_VST3=1)

# textos en espanol dentro del codigo (UTF-8)
target_compile_options(DRUMLAB PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

target_link_libraries(DRUMLAB
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
