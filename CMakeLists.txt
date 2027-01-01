cmake_minimum_required(VERSION 3.20)
project(NesoraFuruProsodyMaker VERSION 0.15.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MSVC)
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:/utf-8>)
endif()

set(NESORA_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/../NesoraFuru" CACHE PATH "NesoraFuru source directory")
set(WX_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/../NesoraFuruVoiceMaker/lib/wxWidgets" CACHE PATH "wxWidgets source directory")
set(NESORA_APP_COMMON "${CMAKE_CURRENT_SOURCE_DIR}/../NesoraFuruVoiceManager/shared" CACHE PATH "Shared application headers and build tools")
include("${NESORA_APP_COMMON}/cmake/NesoraSourcePaths.cmake")
if(EXISTS "${WX_SOURCE}/CMakeLists.txt")
    set(wxBUILD_SHARED OFF CACHE BOOL "")
    set(wxUSE_WEBVIEW OFF CACHE BOOL "")
    if(MSVC)
        set(wxBUILD_USE_STATIC_RUNTIME ON CACHE BOOL "")
        if(wxBUILD_USE_STATIC_RUNTIME)
            set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
        endif()
    endif()
    add_subdirectory("${WX_SOURCE}" wx EXCLUDE_FROM_ALL)
else()
    find_package(wxWidgets CONFIG REQUIRED COMPONENTS core base)
endif()

if(NOT EXISTS "${NESORA_APP_COMMON}/include/NesoraMakerEngine.h")
    message(FATAL_ERROR "Set NESORA_APP_COMMON to the VoiceManager shared directory.")
endif()
if(NOT EXISTS "${NESORA_SOURCE}/src/NesoraCAPI.h" OR NOT EXISTS "${NESORA_SOURCE}/src/NesoraWave.h")
    message(FATAL_ERROR "Set NESORA_SOURCE to the engine source with the C API and WAV headers.")
endif()
find_path(JSON_INCLUDE nlohmann/json.hpp HINTS "${NESORA_SOURCE}/lib/json/include" REQUIRED)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS data/defaults.json)
file(READ data/defaults.json DEFAULT_RULES)
configure_file(src/Defaults.h.in Defaults.h @ONLY)
add_library(Rules STATIC src/Rules.cpp)
target_include_directories(Rules PUBLIC src "${JSON_INCLUDE}" PRIVATE "${CMAKE_CURRENT_BINARY_DIR}" "${NESORA_APP_COMMON}/include")

add_executable(NesoraFuruProsodyMaker WIN32 src/App.cpp src/Editor.cpp src/Graph.cpp src/Preview.cpp)
# The entry point allocates the frame. Keep both objects in sync even if
# Ninja cannot parse localized MSVC /showIncludes messages.
if(MSVC AND CMAKE_GENERATOR MATCHES "Ninja")
    set_property(SOURCE src/App.cpp src/Editor.cpp APPEND PROPERTY OBJECT_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Editor.h" "${CMAKE_CURRENT_SOURCE_DIR}/src/MakerLink.h")
endif()
target_include_directories(NesoraFuruProsodyMaker PRIVATE "${NESORA_APP_COMMON}/include" "${NESORA_SOURCE}/src")
target_link_libraries(NesoraFuruProsodyMaker PRIVATE Rules wx::core wx::base)
if(WIN32)
    target_sources(NesoraFuruProsodyMaker PRIVATE resources/app.rc)
    target_include_directories(NesoraFuruProsodyMaker PRIVATE "$<$<COMPILE_LANGUAGE:RC>:${CMAKE_CURRENT_SOURCE_DIR}/resources>")
    set_property(SOURCE resources/app.rc APPEND PROPERTY OBJECT_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/resources/prosody-maker.ico")
endif()
# Localized MSVC /showIncludes output may omit shared headers from Ninja's dependency graph.
if(MSVC AND CMAKE_GENERATOR MATCHES "Ninja")
    set_property(SOURCE src/Editor.cpp src/App.cpp APPEND PROPERTY OBJECT_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Editor.h")
    set_property(SOURCE src/Rules.cpp APPEND PROPERTY OBJECT_DEPENDS "${NESORA_APP_COMMON}/include/NesoraVoiceFormat.h")
    set_property(SOURCE src/App.cpp src/Editor.cpp src/Preview.cpp APPEND PROPERTY OBJECT_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Preview.h" "${NESORA_APP_COMMON}/include/NesoraPreviewChannel.h")
    set_property(SOURCE src/Preview.cpp APPEND PROPERTY OBJECT_DEPENDS
        "${NESORA_APP_COMMON}/include/NesoraPreviewDictionary.h"
        "${NESORA_APP_COMMON}/include/NesoraPreviewPcm.h"
        "${NESORA_APP_COMMON}/include/NesoraPreviewRules.h"
        "${NESORA_APP_COMMON}/include/NesoraEngineSelection.h"
        "${NESORA_APP_COMMON}/include/NesoraVoiceFormat.h"
        "${NESORA_APP_COMMON}/include/NesoraMakerEngine.h" "${NESORA_APP_COMMON}/include/NesoraUserDirectory.h")
endif()

include("${NESORA_APP_COMMON}/cmake/NesoraApplication.cmake")
nesora_application_info(NesoraFuruProsodyMaker "音諳零号機四型 韻律制作器" "NesoraFuruProsodyMaker" APP)
if(MSVC AND CMAKE_GENERATOR MATCHES "Ninja")
    set_property(SOURCE src/Editor.cpp APPEND PROPERTY OBJECT_DEPENDS
        "${NESORA_APP_COMMON}/include/NesoraBackupHistory.h" "${NESORA_APP_COMMON}/include/NesoraMakerBackups.h"
        "${NESORA_APP_COMMON}/include/NesoraDirectoryLock.h"
        "${NESORA_APP_COMMON}/include/NesoraMakerSettings.h" "${NESORA_APP_COMMON}/include/NesoraPreviewStatus.h"
        "${NESORA_APP_COMMON}/include/NesoraPreviewWave.h" "${NESORA_SOURCE}/src/NesoraWave.h"
        "${NESORA_APP_COMMON}/include/NesoraWaveExport.h"
        "${NESORA_APP_COMMON}/include/NesoraEngineLoader.h" "${NESORA_APP_COMMON}/include/NesoraEngineSelection.h"
        "${NESORA_APP_COMMON}/include/NesoraPreferences.h" "${NESORA_APP_COMMON}/include/NesoraUserDirectory.h"
        "${NESORA_APP_COMMON}/include/NesoraAbout.h" "${NESORA_APP_COMMON}/include/NesoraLicenseViewer.h"
        "${NESORA_APP_COMMON}/include/NesoraMakerUi.h" "${CMAKE_CURRENT_BINARY_DIR}/NesoraAppInfo.h")
    set_property(SOURCE src/Editor.cpp APPEND PROPERTY OBJECT_DEPENDS
        "${NESORA_APP_COMMON}/include/NesoraDialogs.h" "${NESORA_APP_COMMON}/include/NesoraDocumentFile.h")
    set_property(SOURCE src/Editor.cpp APPEND PROPERTY OBJECT_DEPENDS
        "${NESORA_APP_COMMON}/include/NesoraFeedback.h")
    set_property(SOURCE src/Editor.cpp src/Graph.cpp APPEND PROPERTY OBJECT_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/Graph.h" "${NESORA_APP_COMMON}/include/NesoraTheme.h")
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(RulesTests tests/RulesTests.cpp)
    target_link_libraries(RulesTests PRIVATE Rules)
    add_test(NAME Rules COMMAND RulesTests)
endif()

if(WIN32)
    include("${NESORA_APP_COMMON}/cmake/NesoraPackage.cmake")
    nesora_packages(prosody-maker NesoraFuruProsodyMaker "${WX_SOURCE}")
endif()
