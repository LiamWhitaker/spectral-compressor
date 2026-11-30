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

# JUCE ships the JS side of its C++<->web bridge. Copy it next to our UI files
# so it gets embedded in the plugin and served to the web view.
set(UI_GEN_DIR ${CMAKE_BINARY_DIR}/ui_gen)
configure_file(
    ${juce_SOURCE_DIR}/modules/juce_gui_extra/native/javascript/index.js
    ${UI_GEN_DIR}/juce_frontend.js
    COPYONLY)
# index.js does `import "./check_native_interop.js"`, so that file must ship too.
configure_file(
    ${juce_SOURCE_DIR}/modules/juce_gui_extra/native/javascript/check_native_interop.js
    ${UI_GEN_DIR}/check_native_interop.js
    COPYONLY)

# Embed the UI files into the binary (exposed as BinaryData::index_html etc.)
juce_add_binary_data(WebGainUI SOURCES
    ui/index.html
    ${UI_GEN_DIR}/juce_frontend.js
    ${UI_GEN_DIR}/check_native_interop.js)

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
    Source/PluginEditor.h)

target_compile_definitions(WebGain PUBLIC
    JUCE_WEB_BROWSER=1
    JUCE_USE_WIN_WEBVIEW2_WITH_STATIC_LINKING=1
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(WebGain
    PRIVATE
        WebGainUI
        juce::juce_audio_utils
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
