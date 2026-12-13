cmake_minimum_required(VERSION 3.22)

# One plugin for both Apple Silicon and Intel Macs.
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")

project(Maestro VERSION 1.0.0)

if(DEFINED JUCE_DIR)
    add_subdirectory(${JUCE_DIR} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.14
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(Maestro
    COMPANY_NAME "BdV"
    BUNDLE_ID com.bdv.maestro
    PLUGIN_MANUFACTURER_CODE BdVm
    PLUGIN_CODE Mstr
    FORMATS AU VST3
    PRODUCT_NAME "Maestro"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    VST3_CATEGORIES Instrument)

target_sources(Maestro PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Skin.cpp)

# Hand-drawn puppet parts: every PNG in Assets/art is built in automatically (see Assets/art/ART-GUIDE.txt).
file(GLOB MAESTRO_ART CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Assets/art/art_*.png")

# The spoken count: add count_5.wav ... count_7.wav here when they exist.
juce_add_binary_data(MaestroData SOURCES
    ${MAESTRO_ART}
    Assets/signature.png
    Assets/voice/count_1.wav
    Assets/voice/count_2.wav
    Assets/voice/count_3.wav
    Assets/voice/count_4.wav
    Assets/fonts/anton.ttf
    Assets/fonts/bitter_italic.ttf
    Assets/fonts/montserrat_semibold.ttf
    Assets/fonts/montserrat_extrabold.ttf
    Assets/fonts/archivo_black.ttf)

target_compile_features(Maestro PRIVATE cxx_std_17)

target_compile_definitions(Maestro PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Maestro
    PRIVATE
        MaestroData
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
