cmake_minimum_required(VERSION 3.22)
project(EgoNerve VERSION 0.9.1 LANGUAGES C CXX)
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
add_executable(EgoNerveWornTests Test/worn_tests.cpp Source/WornEffects.cpp)
target_include_directories(EgoNerveWornTests PRIVATE Source)
if(MSVC)
    target_compile_options(EgoNerveWornTests PRIVATE /W4 /utf-8)
endif()
add_test(NAME EgoNerveWornTests COMMAND EgoNerveWornTests)
add_executable(EgoNerveFormantTests Test/formant_tests.cpp Source/FormantVoice.cpp)
target_include_directories(EgoNerveFormantTests PRIVATE Source)
if(MSVC)
    target_compile_options(EgoNerveFormantTests PRIVATE /W4 /utf-8)
endif()
add_test(NAME EgoNerveFormantTests COMMAND EgoNerveFormantTests)

set(JUCE_PATH "C:/Users/nnull/dev/JUCE" CACHE PATH "JUCE source tree")
add_subdirectory(${JUCE_PATH} JUCE EXCLUDE_FROM_ALL)
juce_add_binary_data(EgoNerveRecordings HEADER_NAME RecordedAudio.h NAMESPACE RecordedAudio SOURCES Assets/metal_bowl.wav Assets/glass_jar.wav)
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
target_sources(EgoNerve PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/NerveCore.cpp Source/TextureRack.cpp Source/ExtraEffects.cpp Source/WornEffects.cpp Source/FormantVoice.cpp Source/NaturalRecordings.cpp Source/Theme.cpp)
target_compile_definitions(EgoNerve PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 EGO_VMP_MARKERS=1)
target_link_libraries(EgoNerve PRIVATE EgoNerveRecordings juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_cryptography juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)
if(MSVC)
    target_compile_options(EgoNerve PRIVATE /utf-8)
    target_link_directories(EgoNerve PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/Source")
endif()

add_library(EgoNerveRack SHARED Source/NerveCore.cpp Source/TextureRack.cpp Source/ExtraEffects.cpp Source/WornEffects.cpp Source/FormantVoice.cpp Source/NaturalRecordings.cpp)
target_link_libraries(EgoNerveRack PRIVATE EgoNerveRecordings juce::juce_dsp)
target_compile_definitions(EgoNerveRack PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)

juce_add_console_app(EgoNerveExtraTests PRODUCT_NAME "EgoNerve Extra Effects Tests")
target_sources(EgoNerveExtraTests PRIVATE Test/extra_tests.cpp Source/ExtraEffects.cpp)
target_include_directories(EgoNerveExtraTests PRIVATE Source)
target_compile_definitions(EgoNerveExtraTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(EgoNerveExtraTests PRIVATE juce::juce_dsp)
add_test(NAME EgoNerveExtraTests COMMAND EgoNerveExtraTests)

juce_add_console_app(EgoNerveRegression PRODUCT_NAME "EgoNerve Regression")
target_sources(EgoNerveRegression PRIVATE Test/plugin_tests.cpp)
target_include_directories(EgoNerveRegression PRIVATE Source)
target_link_libraries(EgoNerveRegression PRIVATE EgoNerve juce::juce_audio_utils juce::juce_dsp)
add_test(NAME EgoNerveRegression COMMAND EgoNerveRegression)
set_tests_properties(EgoNerveRegression PROPERTIES ENVIRONMENT "EGO_NERVE_OFFLINE_TEST=1")

juce_add_console_app(EgoNerveHost PRODUCT_NAME "EgoNerve Host")
target_sources(EgoNerveHost PRIVATE Test/host_tools.cpp)
target_compile_definitions(EgoNerveHost PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(EgoNerveHost PRIVATE juce::juce_audio_utils)
add_test(NAME EgoNerveVST3Host COMMAND EgoNerveHost --verify $<TARGET_FILE:EgoNerve_VST3>)

juce_add_console_app(EgoNerveLicenseTests PRODUCT_NAME "EgoNerve Licence Tests")
target_sources(EgoNerveLicenseTests PRIVATE Test/license_tests.cpp)
target_include_directories(EgoNerveLicenseTests PRIVATE Source)
target_compile_definitions(EgoNerveLicenseTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(EgoNerveLicenseTests PRIVATE juce::juce_cryptography)
add_test(NAME EgoNerveLicenseTests COMMAND EgoNerveLicenseTests)

juce_add_console_app(EgoNerveClockTests PRODUCT_NAME "EgoNerve Clock Tests")
target_sources(EgoNerveClockTests PRIVATE Test/license_clock_tests.cpp)
target_include_directories(EgoNerveClockTests PRIVATE Source)
target_link_libraries(EgoNerveClockTests PRIVATE juce::juce_cryptography)
add_test(NAME EgoNerveClockTests COMMAND EgoNerveClockTests)

juce_add_console_app(EgoNerveAttackTests PRODUCT_NAME "EgoNerve Licence Negative Tests")
target_sources(EgoNerveAttackTests PRIVATE Test/license_attack_tests.cpp)
target_include_directories(EgoNerveAttackTests PRIVATE Source)
target_link_libraries(EgoNerveAttackTests PRIVATE juce::juce_cryptography)
add_test(NAME EgoNerveAttackTests COMMAND EgoNerveAttackTests)
