cmake_minimum_required(VERSION 3.22)
project(EgoNerve VERSION 0.2.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MSVC)
    cmake_policy(SET CMP0091 NEW)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
add_library(EgoNerveCore SHARED Source/NerveCore.cpp)
target_include_directories(EgoNerveCore PUBLIC Source)
if(MSVC)
    target_compile_options(EgoNerveCore PRIVATE /W4 /utf-8)
endif()
add_executable(EgoNerveCoreTests Test/core_tests.cpp Source/NerveCore.cpp)
target_include_directories(EgoNerveCoreTests PRIVATE Source)
include(CTest)
add_test(NAME EgoNerveCoreTests COMMAND EgoNerveCoreTests)

set(JUCE_PATH "C:/Users/nnull/dev/JUCE" CACHE PATH "JUCE source tree")
add_subdirectory(${JUCE_PATH} JUCE EXCLUDE_FROM_ALL)
juce_add_plugin(EgoNerve
    COMPANY_NAME "EgoiStyle"
    BUNDLE_ID "ru.ego-one.egonerve"
    PLUGIN_MANUFACTURER_CODE Egoi
    PLUGIN_CODE EgNv
    PRODUCT_NAME "EgoNerve"
    FORMATS VST3
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Modulation Distortion)
target_sources(EgoNerve PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/NerveCore.cpp Source/TextureRack.cpp)
target_compile_definitions(EgoNerve PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(EgoNerve PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)
if(MSVC)
    target_compile_options(EgoNerve PRIVATE /utf-8)
endif()

add_library(EgoNerveRack SHARED Source/NerveCore.cpp Source/TextureRack.cpp)
target_link_libraries(EgoNerveRack PRIVATE juce::juce_dsp)
target_compile_definitions(EgoNerveRack PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)

juce_add_console_app(EgoNerveRegression PRODUCT_NAME "EgoNerve Regression")
target_sources(EgoNerveRegression PRIVATE Test/plugin_tests.cpp)
target_include_directories(EgoNerveRegression PRIVATE Source)
target_link_libraries(EgoNerveRegression PRIVATE EgoNerve juce::juce_audio_utils juce::juce_dsp)
add_test(NAME EgoNerveRegression COMMAND EgoNerveRegression)

juce_add_console_app(EgoNerveHost PRODUCT_NAME "EgoNerve Host")
target_sources(EgoNerveHost PRIVATE Test/host_tools.cpp)
target_compile_definitions(EgoNerveHost PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(EgoNerveHost PRIVATE juce::juce_audio_utils)
add_test(NAME EgoNerveVST3Host COMMAND EgoNerveHost --verify $<TARGET_FILE:EgoNerve_VST3>)
