cmake_minimum_required(VERSION 3.22)

project(StudioSpringReverb VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS deployment version")
endif()

option(STUDIO_SPRING_REVERB_COPY_PLUGIN "Copy built plugins to system plugin directories after build" OFF)

# Locate JUCE:
#   1. Explicit -DJUCE_DIR=/path/to/JUCE
#   2. Local ./JUCE checkout inside repository
#   3. Automatic shallow fetch from GitHub via FetchContent
set(JUCE_DIR "" CACHE PATH "Path to an existing local JUCE checkout")
set(JUCE_GIT_TAG "9.0.6" CACHE STRING "JUCE Git tag to fetch when JUCE_DIR is not specified")

if(JUCE_DIR AND EXISTS "${JUCE_DIR}/CMakeLists.txt")
    message(STATUS "Using local JUCE checkout: ${JUCE_DIR}")
    add_subdirectory("${JUCE_DIR}" "${CMAKE_BINARY_DIR}/JUCE" EXCLUDE_FROM_ALL)
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
    message(STATUS "Using bundled JUCE checkout: ${CMAKE_CURRENT_SOURCE_DIR}/JUCE")
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/JUCE" "${CMAKE_BINARY_DIR}/JUCE" EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    message(STATUS "Fetching JUCE ${JUCE_GIT_TAG} from GitHub...")
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        ${JUCE_GIT_TAG}
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(JUCE)
endif()

set(STUDIO_SPRING_REVERB_FORMATS VST3 LV2 Standalone)
if(APPLE)
    list(APPEND STUDIO_SPRING_REVERB_FORMATS AU)
endif()

juce_add_plugin(StudioSpringReverb
    PRODUCT_NAME                "Studio Spring Reverb"
    PLUGIN_NAME                 "Studio Spring Reverb"
    DESCRIPTION                 "Studio Spring Reverb"
    COMPANY_NAME                "Haba the Jut"
    COMPANY_WEBSITE             "https://hagenbarz.de"
    COMPANY_EMAIL               "mail@hagenbarz.de"
    BUNDLE_ID                   "com.HabatheJut.StudioSpringReverb"
    PLUGIN_MANUFACTURER_CODE    HbTJ
    PLUGIN_CODE                 N5hj
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     ${STUDIO_SPRING_REVERB_COPY_PLUGIN}
    VST3_CATEGORIES             Fx Reverb
    AU_MAIN_TYPE                kAudioUnitType_Effect
    LV2URI                      "https://hagenbarz.de/plugins/StudioSpringReverb"
    FORMATS                     ${STUDIO_SPRING_REVERB_FORMATS}
)

juce_generate_juce_header(StudioSpringReverb)

target_sources(StudioSpringReverb
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginProcessor.h
        Source/PluginEditor.cpp
        Source/PluginEditor.h
        Source/SpringTankDSP.h
        Source/PresetManager.h
        Source/RackLookAndFeel.h
        Source/SpringVisualizer.h
        Source/LevelMeter.h
)

target_compile_definitions(StudioSpringReverb
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_STRICT_REFCOUNTEDPOINTER=1
)

if(MSVC)
    target_compile_options(StudioSpringReverb PRIVATE /utf-8)
    target_compile_definitions(StudioSpringReverb PRIVATE NOMINMAX _USE_MATH_DEFINES)
endif()

target_link_libraries(StudioSpringReverb
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)
