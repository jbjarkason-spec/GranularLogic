cmake_minimum_required(VERSION 3.22)

# Universal (Apple Silicon + Intel) build on macOS
if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Build architectures")
endif()

project(GranularLogic VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

option(GRANULARLOGIC_BUILD_TESTS "Build the offline render test" OFF)
option(GRANULARLOGIC_COPY_AFTER_BUILD "Install the plug-ins into the user plug-in folders after building" ON)

# ---- JUCE ---------------------------------------------------------------------------------
# Use a local checkout with -DJUCE_DIR=/path/to/JUCE, otherwise download JUCE 8.0.4.
if(DEFINED JUCE_DIR)
    add_subdirectory(${JUCE_DIR} ${CMAKE_BINARY_DIR}/JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

# The VST3 manifest step runs the plug-in at build time, which is impossible when cross-compiling
if(CMAKE_CROSSCOMPILING)
    set(GRANULARLOGIC_VST3_MANIFEST FALSE)
else()
    set(GRANULARLOGIC_VST3_MANIFEST TRUE)
endif()

if(APPLE)
    set(GRANULARLOGIC_FORMATS AU VST3 Standalone)
elseif(WIN32)
    set(GRANULARLOGIC_FORMATS VST3 Standalone)
else()
    set(GRANULARLOGIC_FORMATS VST3)
endif()

juce_add_plugin(GranularLogic
    COMPANY_NAME "GranularLogic"
    BUNDLE_ID com.granularlogic.granularlogic
    PRODUCT_NAME "GranularLogic"
    # Codes kept from the plug-in's original name (Transmute) so existing projects keep loading it
    PLUGIN_MANUFACTURER_CODE Tmau
    PLUGIN_CODE Tmt1
    FORMATS ${GRANULARLOGIC_FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD ${GRANULARLOGIC_COPY_AFTER_BUILD}
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    VST3_CATEGORIES Instrument Synth
    VST3_AUTO_MANIFEST ${GRANULARLOGIC_VST3_MANIFEST}
    DESCRIPTION "Four-source morphing synthesizer")

set(GRANULARLOGIC_SOURCES
    Source/Params.cpp
    Source/Presets.cpp
    Source/DSP/SynthEngine.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_sources(GranularLogic PRIVATE ${GRANULARLOGIC_SOURCES})

set(GRANULARLOGIC_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)
if(UNIX AND NOT APPLE)
    list(APPEND GRANULARLOGIC_DEFS JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0 JUCE_USE_XSHM=0 JUCE_ALSA=0 JUCE_JACK=0)
endif()
target_compile_definitions(GranularLogic PUBLIC ${GRANULARLOGIC_DEFS})

set(GRANULARLOGIC_LIBS juce::juce_audio_processors juce::juce_audio_formats juce::juce_dsp juce::juce_gui_basics)
if(APPLE OR WIN32)
    list(APPEND GRANULARLOGIC_LIBS juce::juce_audio_utils)
endif()

if(MINGW)
    target_compile_options(GranularLogic PRIVATE -include ${CMAKE_CURRENT_SOURCE_DIR}/cmake/mingw_compat.h)
    target_link_options(GranularLogic INTERFACE -static)   # bundle libc++/libunwind into the plug-in
    # MinGW ignores MSVC's #pragma comment(lib), so list the Windows system libraries JUCE needs
    target_link_libraries(GranularLogic PRIVATE winmm shlwapi version ws2_32 wininet ole32 oleaut32 uuid imm32
        comdlg32 gdi32 user32 shell32 dwrite d2d1 d3d11 dxgi dxguid comctl32 setupapi rpcrt4 crypt32 iphlpapi
        dwmapi uxtheme advapi32 kernel32 dcomp dbghelp sapi ksuser mfplat mfuuid wmcodecdspuuid strmiids runtimeobject)
endif()

target_link_libraries(GranularLogic
    PRIVATE ${GRANULARLOGIC_LIBS}
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# MSVC links Common Controls v6 automatically; MinGW needs an explicit manifest or the
# plug-in fails to load with "entry point TaskDialogIndirect not found".
if(MINGW)
    if(TARGET GranularLogic_VST3)
        target_sources(GranularLogic_VST3 PRIVATE cmake/mingw_manifest_dll.rc)
    endif()
    if(TARGET GranularLogic_Standalone)
        target_sources(GranularLogic_Standalone PRIVATE cmake/mingw_manifest_exe.rc)
    endif()
endif()

# ---- Offline render test --------------------------------------------------------------------
if(GRANULARLOGIC_BUILD_TESTS)
    juce_add_console_app(GranularLogicRender PRODUCT_NAME "GranularLogicRender")
    target_sources(GranularLogicRender PRIVATE ${GRANULARLOGIC_SOURCES} tests/RenderTest.cpp)
    target_compile_definitions(GranularLogicRender PRIVATE ${GRANULARLOGIC_DEFS} JUCE_STANDALONE_APPLICATION=1)
    target_link_libraries(GranularLogicRender PRIVATE ${GRANULARLOGIC_LIBS} PUBLIC juce::juce_recommended_config_flags)
endif()
