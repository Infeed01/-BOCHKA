cmake_minimum_required(VERSION 3.22)
project(BOCHKA VERSION 0.2.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(DEFINED JUCE_SOURCE_DIR_LOCAL)
    add_subdirectory(${JUCE_SOURCE_DIR_LOCAL} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.10
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

set(BOCHKA_FORMATS VST3)
if(APPLE)
    list(APPEND BOCHKA_FORMATS AU)
endif()

juce_add_plugin(Bochka
    COMPANY_NAME "INFEED"
    BUNDLE_ID com.infeed.bochka
    PLUGIN_MANUFACTURER_CODE Infd
    PLUGIN_CODE IfBk
    FORMATS ${BOCHKA_FORMATS}
    PRODUCT_NAME "BOCHKA"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    AU_MAIN_TYPE kAudioUnitType_Effect
    VST3_CATEGORIES Fx Distortion)

target_sources(Bochka PRIVATE Source/PluginProcessor.cpp Source/WebEditor.cpp)

# interfaccia web (HTML, immagini, font) incorporata nel plugin: funziona offline
juce_add_binary_data(BochkaUI SOURCES
    ui/index.html ui/knob.webp ui/logo.webp
    ui/Oswald.ttf ui/ShareTechMono.ttf ui/BigShoulders.ttf)

target_compile_definitions(Bochka PUBLIC JUCE_WEB_BROWSER=1 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(Bochka
    PRIVATE
        BochkaUI
        juce::juce_audio_processors
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
