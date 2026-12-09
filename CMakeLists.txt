# SPDX-License-Identifier: GPL-3.0-or-later
cmake_minimum_required(VERSION 3.22)

# macOS: minimum version (for a universal build pass -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")
# Windows: static C++ runtime (no Visual C++ redistributable needed)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(SonicPen VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE (AGPLv3, compatible with SonicPen's GPLv3). To use a local copy: -DJUCE_DIR=/path/to/JUCE
set(JUCE_DIR "" CACHE PATH "Local JUCE checkout (empty = download)")
if(JUCE_DIR)
    add_subdirectory(${JUCE_DIR} juce)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 9.0.6
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

set(SONICPEN_FORMATS Standalone VST3)
if(APPLE)
    list(APPEND SONICPEN_FORMATS AU)
elseif(UNIX)
    list(APPEND SONICPEN_FORMATS LV2)
endif()

juce_add_plugin(SonicPen
    PRODUCT_NAME "SonicPen"
    COMPANY_NAME "ixi audio"
    COMPANY_WEBSITE "https://www.ixi-audio.net"
    BUNDLE_ID net.ixi-audio.sonicpen
    PLUGIN_MANUFACTURER_CODE Ixia
    PLUGIN_CODE Snpn
    FORMATS ${SONICPEN_FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    VST3_CATEGORIES Instrument Synth
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    LV2URI "https://www.ixi-audio.net/plugins/sonicpen"
    COPY_PLUGIN_AFTER_BUILD FALSE)

set(SONICPEN_SOURCES
    plugin/Source/dsp/SonicEngine.cpp
    plugin/Source/dsp/Effects.cpp
    plugin/Source/Score.cpp
    plugin/Source/Generators.cpp
    plugin/Source/Model.cpp
    plugin/Source/PluginProcessor.cpp
    plugin/Source/PluginEditor.cpp
    plugin/Source/ui/SonicLookAndFeel.cpp
    plugin/Source/ui/TopBar.cpp
    plugin/Source/ui/CanvasComponent.cpp
    plugin/Source/ui/ToolBars.cpp
    plugin/Source/ui/PanelComponent.cpp
    plugin/Source/ui/HelpOverlay.cpp)
# own Standalone app (Options menu = Audio/MIDI Settings only); compiles to nothing outside the Standalone
target_sources(SonicPen PRIVATE ${SONICPEN_SOURCES} plugin/Source/StandaloneApp.cpp)

juce_add_binary_data(SonicPenAssets SOURCES plugin/Resources/ixi_logo.png)

set(SONICPEN_DEFINITIONS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0
    JUCE_STRICT_REFCOUNTEDPOINTER=1
    SONICPEN_VERSION="${PROJECT_VERSION}")   # shown next to the title (same as the tag)
target_compile_definitions(SonicPen PUBLIC ${SONICPEN_DEFINITIONS} JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1)
# Linux Standalone: JACK as well as ALSA, so with PipeWire (pipewire-jack) or jackd SonicPen is a client of its own
# in qpwgraph / Helvum / Carla. JUCE loads libjack at run time (no new dependency); the headers come from libjack-dev.
if(UNIX AND NOT APPLE)
    target_compile_definitions(SonicPen PUBLIC JUCE_JACK=1)
endif()

set(SONICPEN_MODULES juce::juce_audio_utils juce::juce_audio_formats juce::juce_dsp)
target_link_libraries(SonicPen
    PRIVATE
        SonicPenAssets
        ${SONICPEN_MODULES}
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

option(SONICPEN_BUILD_TESTS "Build the tests" ON)
if(SONICPEN_BUILD_TESTS)
    enable_testing()

    # Engine tests: the pure DSP (no JUCE)
    add_executable(sonicpen_engine_tests plugin/tests/engine_tests.cpp plugin/Source/dsp/SonicEngine.cpp)
    add_test(NAME engine_44k COMMAND sonicpen_engine_tests 44100)
    add_test(NAME engine_48k COMMAND sonicpen_engine_tests 48000)
    add_test(NAME engine_96k COMMAND sonicpen_engine_tests 96000)

    # Plugin tests: Processor + Model + Editor (needs an X server, e.g. xvfb-run)
    juce_add_gui_app(sonicpen_plugin_tests PRODUCT_NAME "sonicpen_plugin_tests")
    target_sources(sonicpen_plugin_tests PRIVATE plugin/tests/plugin_tests.cpp ${SONICPEN_SOURCES})
    target_compile_definitions(sonicpen_plugin_tests PRIVATE ${SONICPEN_DEFINITIONS} JUCE_STANDALONE_APPLICATION=1)
    target_link_libraries(sonicpen_plugin_tests PRIVATE SonicPenAssets ${SONICPEN_MODULES}
        juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
    add_test(NAME plugin_integration COMMAND sonicpen_plugin_tests)

    # Host tests: load the built VST3 (and LV2 on Linux) like a DAW
    juce_add_gui_app(sonicpen_host_tests PRODUCT_NAME "sonicpen_host_tests")
    target_sources(sonicpen_host_tests PRIVATE plugin/tests/host_tests.cpp)
    target_compile_definitions(sonicpen_host_tests PRIVATE
        JUCE_PLUGINHOST_VST3=1 JUCE_PLUGINHOST_LV2=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(sonicpen_host_tests PRIVATE
        juce::juce_audio_processors juce::juce_audio_formats juce::juce_gui_basics
        juce::juce_recommended_config_flags)
    set(HOST_TEST_ARGS "$<GENEX_EVAL:$<TARGET_PROPERTY:SonicPen_VST3,JUCE_PLUGIN_ARTEFACT_FILE>>")
    add_dependencies(sonicpen_host_tests SonicPen_VST3)
    if(TARGET SonicPen_LV2)
        add_dependencies(sonicpen_host_tests SonicPen_LV2)
        list(APPEND HOST_TEST_ARGS "$<GENEX_EVAL:$<TARGET_PROPERTY:SonicPen_LV2,JUCE_PLUGIN_ARTEFACT_FILE>>")
    endif()
    add_test(NAME host_plugins COMMAND sonicpen_host_tests ${HOST_TEST_ARGS})
endif()
