cmake_minimum_required(VERSION 3.24)

# ==============================================================================
# Plugin identity -- everything that names the plugin lives in this block.
# NOTE: the manufacturer/plugin codes and the bundle id identify the plugin to
# DAWs. Changing them after release makes existing projects lose the plugin.
# The manufacturer code is shared with Synthia / IRene / Prog Delay.
# ==============================================================================
set(ML_PLUGIN_NAME        "Mellonie")
set(ML_TARGET             "Mellonie")
set(ML_VERSION            "0.3.1")
set(ML_COMPANY_NAME       "anschae")
set(ML_MANUFACTURER_CODE  "Ansc")   # same as Synthia / IRene / Prog Delay
set(ML_PLUGIN_CODE        "Mlni")
set(ML_BUNDLE_ID          "com.anschae.mellonie")
set(ML_JUCE_TAG           "8.0.15")  # pinned JUCE release
set(ML_CATCH2_TAG         "v3.16.1") # pinned Catch2 release
set(ML_NAMCORE_TAG        "v0.6.0")  # NeuralAmpModelerCore (MIT): plays A1, A2-Full / A2-Lite (fast path), LSTM, containers
set(ML_EIGEN_VERSION      "3.4.0")   # Eigen (MPL2), header only

# ==============================================================================
# Platform settings (must be set before project())
# ==============================================================================
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "macOS architectures (universal)")
# Static MSVC runtime: no VC++ redistributable needed on the user's machine.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>" CACHE STRING "MSVC runtime")

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE "Release" CACHE STRING "Build type" FORCE)
endif()

project(Mellonie VERSION ${ML_VERSION} LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_XCODE_GENERATE_SCHEME OFF)

option(ML_BUILD_TESTS  "Build the Catch2 unit tests" ON)
option(ML_BUILD_PLUGIN "Build the plugin targets (VST3/AU/Standalone)" ON)
option(ML_BUILD_RENDER "Build the mellonie-render offline CLI" ON)
option(ML_BUILD_TOOLS  "Build developer tools (UI snapshot renderer)" OFF)

# ==============================================================================
# Dependencies
# ==============================================================================
include(FetchContent)
FetchContent_Declare(juce
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        ${ML_JUCE_TAG}
    GIT_SHALLOW    TRUE
    GIT_PROGRESS   FALSE)
FetchContent_MakeAvailable(juce)

# NAM core and Eigen are only downloaded (SOURCE_SUBDIR points to a folder that does
# not exist, so their own CMake projects are not configured). Submodules of NAM core
# are not fetched; Eigen comes from its release archive.
FetchContent_Declare(namcore
    GIT_REPOSITORY https://github.com/sdatkinson/NeuralAmpModelerCore.git
    GIT_TAG        ${ML_NAMCORE_TAG}
    GIT_SHALLOW    TRUE
    GIT_SUBMODULES ""
    GIT_PROGRESS   FALSE
    SOURCE_SUBDIR  do-not-configure)
FetchContent_Declare(eigen
    URL https://gitlab.com/libeigen/eigen/-/archive/${ML_EIGEN_VERSION}/eigen-${ML_EIGEN_VERSION}.tar.gz
    SOURCE_SUBDIR do-not-configure)
FetchContent_MakeAvailable(namcore eigen)

file(GLOB ML_NAM_SOURCES CONFIGURE_DEPENDS ${namcore_SOURCE_DIR}/NAM/*.cpp ${namcore_SOURCE_DIR}/NAM/*/*.cpp)
# OBJECT library: NAM registers its architectures with static initialisers, which a
# static library would drop at link time ("No config parser registered ...").
add_library(MLNamCore OBJECT ${ML_NAM_SOURCES})
target_include_directories(MLNamCore SYSTEM PUBLIC ${namcore_SOURCE_DIR} ${namcore_SOURCE_DIR}/Dependencies/nlohmann ${eigen_SOURCE_DIR})
target_compile_definitions(MLNamCore PUBLIC NAM_SAMPLE_FLOAT NAM_ENABLE_A2_FAST)
if(WIN32)
    target_compile_definitions(MLNamCore PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
endif()
if(MSVC)
    target_compile_options(MLNamCore PRIVATE /bigobj)
else()
    target_compile_options(MLNamCore PRIVATE -O2 -w)
endif()
set_target_properties(MLNamCore PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(ML_BUILD_TESTS)
    FetchContent_Declare(Catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG        ${ML_CATCH2_TAG}
        GIT_SHALLOW    TRUE
        GIT_PROGRESS   FALSE)
    FetchContent_MakeAvailable(Catch2)
endif()

# ==============================================================================
# Embedded resources: factory sound profiles (JSON), generic pickup profiles,
# fonts (SIL OFL, licences in resources/fonts).
# ==============================================================================
file(GLOB ML_RESOURCE_FILES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/resources/sounds/*.json
    ${CMAKE_CURRENT_SOURCE_DIR}/resources/pickups/*.json
    ${CMAKE_CURRENT_SOURCE_DIR}/resources/fonts/*.ttf)
juce_add_binary_data(MellonieData NAMESPACE MellonieBinary HEADER_NAME MellonieBinary.h SOURCES ${ML_RESOURCE_FILES})

# ==============================================================================
# Shared code: compiled into the plugin, the unit tests and the tools.
# (An INTERFACE library, because JUCE modules must be compiled once per final
# target; a static library would duplicate JUCE symbols.)
# ==============================================================================
add_library(MLShared INTERFACE)

file(GLOB_RECURSE ML_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/src/*.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp)
list(FILTER ML_SOURCES EXCLUDE REGEX ".*/src/PluginEntry\\.cpp$")
target_sources(MLShared INTERFACE ${ML_SOURCES})

# MSVC internal compiler error (C1001) during LTCG code generation of the large
# factory preset table: compile that one file without whole-program optimisation.
if(MSVC)
    set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/src/model/FactoryPresets.cpp
        PROPERTIES COMPILE_OPTIONS "/GL-")
endif()

target_include_directories(MLShared INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/src)

target_compile_definitions(MLShared INTERFACE
    ML_PLUGIN_NAME="${ML_PLUGIN_NAME}"
    ML_COMPANY_NAME="${ML_COMPANY_NAME}"
    ML_VERSION_STRING="${ML_VERSION}"
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0)

target_sources(MLShared INTERFACE $<TARGET_OBJECTS:MLNamCore>)
target_link_libraries(MLShared INTERFACE
    MellonieData
    MLNamCore
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags)

if(MSVC)
    target_compile_options(MLShared INTERFACE /W4 /bigobj)
else()
    target_compile_options(MLShared INTERFACE -Wall -Wextra)
endif()

# ==============================================================================
# Plugin
# ==============================================================================
if(ML_BUILD_PLUGIN)
    set(ML_FORMATS VST3 Standalone)
    if(APPLE)
        list(APPEND ML_FORMATS AU)
    endif()

    juce_add_plugin(${ML_TARGET}
        PRODUCT_NAME                "${ML_PLUGIN_NAME}"
        COMPANY_NAME                "${ML_COMPANY_NAME}"
        BUNDLE_ID                   "${ML_BUNDLE_ID}"
        PLUGIN_MANUFACTURER_CODE    ${ML_MANUFACTURER_CODE}
        PLUGIN_CODE                 ${ML_PLUGIN_CODE}
        FORMATS                     ${ML_FORMATS}
        IS_SYNTH                    FALSE
        NEEDS_MIDI_INPUT            FALSE
        NEEDS_MIDI_OUTPUT           FALSE
        IS_MIDI_EFFECT              FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS TRUE
        MICROPHONE_PERMISSION_ENABLED TRUE
        MICROPHONE_PERMISSION_TEXT  "Mellonie processes the guitar signal from your audio interface."
        AU_MAIN_TYPE                kAudioUnitType_Effect
        VST3_CATEGORIES             Fx
        COPY_PLUGIN_AFTER_BUILD     FALSE)

    target_sources(${ML_TARGET} PRIVATE src/PluginEntry.cpp)
    target_link_libraries(${ML_TARGET} PRIVATE MLShared)
    # Plugins must never run modal loops: they would block the host.
    target_compile_definitions(${ML_TARGET} PUBLIC JUCE_MODAL_LOOPS_PERMITTED=0)
endif()

# ==============================================================================
# Offline render harness: renders synthetic guitar test signals (or a WAV)
# through every factory sound / preset. See tools/Render.cpp.
# ==============================================================================
if(ML_BUILD_RENDER)
    juce_add_console_app(MellonieRender PRODUCT_NAME "mellonie-render")
    target_sources(MellonieRender PRIVATE tools/Render.cpp)
    target_link_libraries(MellonieRender PRIVATE MLShared)
    target_compile_definitions(MellonieRender PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1)
    set_target_properties(MellonieRender PROPERTIES OUTPUT_NAME "mellonie-render")
endif()

# ==============================================================================
# Unit tests (Catch2)
# ==============================================================================
if(ML_BUILD_TESTS)
    enable_testing()

    juce_add_console_app(MellonieTests PRODUCT_NAME "MellonieTests")
    file(GLOB ML_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp
                                                ${CMAKE_CURRENT_SOURCE_DIR}/tests/*.h)
    target_sources(MellonieTests PRIVATE ${ML_TEST_SOURCES})
    target_link_libraries(MellonieTests PRIVATE MLShared Catch2::Catch2)
    target_compile_definitions(MellonieTests PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1
        ML_NAM_EXAMPLES="${namcore_SOURCE_DIR}/example_models")

    add_test(NAME MellonieTests COMMAND MellonieTests)
endif()

# ==============================================================================
# Developer tools (not built by default)
# ==============================================================================
if(ML_BUILD_TOOLS)
    # Renders the editor (all panels) to PNGs without a DAW: handy for checking layouts.
    juce_add_console_app(MellonieSnapshot PRODUCT_NAME "MellonieSnapshot")
    target_sources(MellonieSnapshot PRIVATE tools/Snapshot.cpp)
    target_link_libraries(MellonieSnapshot PRIVATE MLShared)
    target_compile_definitions(MellonieSnapshot PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1)
endif()
