cmake_minimum_required(VERSION 3.22)
project(Masse VERSION 0.3.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
set(MASSE_JUCE_TAG "8.0.4" CACHE STRING "JUCE version")
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG ${MASSE_JUCE_TAG}
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

set(FORMATS VST3)
if(APPLE)
    list(APPEND FORMATS AU)
endif()

juce_add_plugin(Masse
    COMPANY_NAME "Dietcoke audio"
    BUNDLE_ID "com.dietcokeaudio.masse"
    PRODUCT_NAME "Masse"
    PLUGIN_MANUFACTURER_CODE Dcka
    PLUGIN_CODE Mass
    FORMATS ${FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES "Fx|Dynamics|Mastering")

juce_add_binary_data(MasseFonts SOURCES
    Resources/fonts/Outfit-Regular.ttf
    Resources/fonts/Outfit-Medium.ttf
    Resources/fonts/Outfit-SemiBold.ttf)

target_sources(Masse PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(Masse PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

if(MSVC)
    target_compile_options(Masse PRIVATE /utf-8)
endif()

target_link_libraries(Masse
    PRIVATE MasseFonts juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

option(MASSE_TESTS "Build offline test tools" OFF)
if(MASSE_TESTS)
    juce_add_console_app(MasseSnapshot PRODUCT_NAME "MasseSnapshot")
    target_sources(MasseSnapshot PRIVATE tests/snapshot.cpp)
    target_compile_definitions(MasseSnapshot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(MasseSnapshot PRIVATE Masse MasseFonts juce::juce_audio_utils)
endif()
