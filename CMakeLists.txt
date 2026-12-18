cmake_minimum_required(VERSION 3.22)
project(WebGain VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Fetch JUCE at configure time (first run downloads it)
include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.6
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

# Windows: JUCE's web view needs the Microsoft WebView2 SDK (a NuGet package).
# Download and unpack it ourselves so no manual NuGet setup is needed.
if(WIN32 AND NOT JUCE_WEBVIEW2_PACKAGE_LOCATION)
    set(WEBVIEW2_VERSION 1.0.2739.15)
    set(WEBVIEW2_ROOT ${CMAKE_BINARY_DIR}/webview2)
    set(WEBVIEW2_DIR ${WEBVIEW2_ROOT}/Microsoft.Web.WebView2.${WEBVIEW2_VERSION})
    if(NOT EXISTS ${WEBVIEW2_DIR}/build/native/include/WebView2.h)
        message(STATUS "Downloading WebView2 SDK ${WEBVIEW2_VERSION}")
        file(DOWNLOAD
            https://www.nuget.org/api/v2/package/Microsoft.Web.WebView2/${WEBVIEW2_VERSION}
            ${WEBVIEW2_ROOT}/webview2.zip
            STATUS dl_status)
        list(GET dl_status 0 dl_code)
        if(NOT dl_code EQUAL 0)
            message(FATAL_ERROR "Failed to download WebView2 SDK: ${dl_status}")
        endif()
        file(ARCHIVE_EXTRACT INPUT ${WEBVIEW2_ROOT}/webview2.zip DESTINATION ${WEBVIEW2_DIR})
    endif()
    set(JUCE_WEBVIEW2_PACKAGE_LOCATION ${WEBVIEW2_ROOT} CACHE PATH "" FORCE)
endif()

# Dev mode: the plugin's web view loads the Vite dev server (hot reload) instead of the
# embedded UI. Off by default; deploy.ps1 -Dev turns it on.
option(WEBGAIN_DEV_SERVER "Load the UI from the Vite dev server (http://localhost:5173)" OFF)

# --- UI (Vite) ---------------------------------------------------------------
# JUCE ships the JS side of its C++<->web bridge. Copy it into the UI project so
# Vite can import it (index.js also imports check_native_interop.js, so copy both).
set(UI_DIR ${CMAKE_SOURCE_DIR}/ui)
foreach(f index.js check_native_interop.js)
    configure_file(
        ${juce_SOURCE_DIR}/modules/juce_gui_extra/native/javascript/${f}
        ${UI_DIR}/juce/${f}
        COPYONLY)
endforeach()

# The embedded UI is Vite's build output. Make sure it exists so a fresh clone
# configures; day-to-day, deploy.ps1 rebuilds it before each plugin build.
find_program(NPM_EXECUTABLE NAMES npm.cmd npm)
if(NOT EXISTS ${UI_DIR}/dist/index.html)
    if(NOT NPM_EXECUTABLE)
        message(FATAL_ERROR "npm not found. Install Node.js, or run `npm run build` in ui/ yourself.")
    endif()
    message(STATUS "Building UI with Vite")
    if(NOT EXISTS ${UI_DIR}/node_modules)
        execute_process(COMMAND ${NPM_EXECUTABLE} install
            WORKING_DIRECTORY ${UI_DIR} RESULT_VARIABLE npm_result)
        if(NOT npm_result EQUAL 0)
            message(FATAL_ERROR "npm install failed")
        endif()
    endif()
    execute_process(COMMAND ${NPM_EXECUTABLE} run build
        WORKING_DIRECTORY ${UI_DIR} RESULT_VARIABLE npm_result)
    if(NOT npm_result EQUAL 0)
        message(FATAL_ERROR "npm run build failed")
    endif()
endif()

# Embed the built UI into the binary (exposed as BinaryData::index_html, app_js, app_css).
# Vite is configured to emit exactly these three file names.
juce_add_binary_data(WebGainUI SOURCES
    ui/dist/index.html
    ui/dist/app.js
    ui/dist/app.css)

juce_add_plugin(WebGain
    COMPANY_NAME "bytewise"
    PLUGIN_MANUFACTURER_CODE Ynam
    PLUGIN_CODE Wgn1
    FORMATS VST3 Standalone
    PRODUCT_NAME "Web Gain"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_WEBVIEW2 TRUE)

target_sources(WebGain PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginProcessor.h
    Source/PluginEditor.cpp
    Source/PluginEditor.h
    Source/dsp/BandLayout.cpp
    Source/dsp/BandLayout.h
    Source/dsp/SpectralDucker.cpp
    Source/dsp/SpectralDucker.h
    Source/dsp/SpectrumTap.cpp
    Source/dsp/SpectrumTap.h
    Source/dsp/Stft.cpp
    Source/dsp/Stft.h)
target_include_directories(WebGain PRIVATE Source)

# Only PluginEditor.cpp reads this, so flipping it doesn't recompile all of JUCE.
set_source_files_properties(Source/PluginEditor.cpp PROPERTIES
    COMPILE_DEFINITIONS WEBGAIN_DEV_SERVER=$<BOOL:${WEBGAIN_DEV_SERVER}>)

target_compile_definitions(WebGain PUBLIC
    JUCE_WEB_BROWSER=1
    JUCE_USE_WIN_WEBVIEW2_WITH_STATIC_LINKING=1
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(WebGain
    PRIVATE
        WebGainUI
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# --- Tests -------------------------------------------------------------------
# Unit tests for the DSP code (Catch2). Run with: ctest --preset release
option(WEBGAIN_BUILD_TESTS "Build the C++ unit tests" ON)
if(WEBGAIN_BUILD_TESTS)
    FetchContent_Declare(Catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG v3.8.1
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(Catch2)

    juce_add_console_app(WebGainTests PRODUCT_NAME "WebGain Tests")
    target_sources(WebGainTests PRIVATE
        tests/StftTests.cpp
        tests/SpectralDuckerTests.cpp
        Source/dsp/BandLayout.cpp
        Source/dsp/SpectralDucker.cpp
        Source/dsp/SpectrumTap.cpp
        Source/dsp/Stft.cpp)
    target_include_directories(WebGainTests PRIVATE Source)
    target_compile_definitions(WebGainTests PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0)
    target_link_libraries(WebGainTests
        PRIVATE
            Catch2::Catch2WithMain
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)

    enable_testing()
    include(${catch2_SOURCE_DIR}/extras/Catch.cmake)
    catch_discover_tests(WebGainTests)
endif()
