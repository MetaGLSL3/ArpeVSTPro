cmake_minimum_required(VERSION 3.22)
project(ArpeVSTPro VERSION 2.2.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(NOT WIN32)
    message(FATAL_ERROR "ArpeVST Pro builds on Windows only")
endif()

add_compile_options(/utf-8)

option(ARPE_SANITIZE_ADDRESS "Build with AddressSanitizer" OFF)
if(ARPE_SANITIZE_ADDRESS)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
    add_compile_options(/fsanitize=address /Zi)
    add_link_options(/INCREMENTAL:NO /DEBUG)
    foreach(flags CMAKE_C_FLAGS_DEBUG CMAKE_CXX_FLAGS_DEBUG)
        string(REPLACE "/RTC1" "" ${flags} "${${flags}}")
    endforeach()
endif()

include(FetchContent)
FetchContent_Declare(juce GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 9.0.6 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(juce)

file(GLOB_RECURSE CORE_SOURCES CONFIGURE_DEPENDS Source/Core/*.cpp)
file(GLOB_RECURSE APP_SOURCES CONFIGURE_DEPENDS Source/Plugin/*.cpp Source/Ui/*.cpp Source/Visual/*.cpp)
file(GLOB ASSET_FILES CONFIGURE_DEPENDS Assets/Png/*.png Assets/Svg/*.svg Assets/Shaders/*.vert Assets/Shaders/*.frag)

add_library(ArpeCore STATIC ${CORE_SOURCES})
target_include_directories(ArpeCore PUBLIC Source)

juce_add_binary_data(ArpeAssets NAMESPACE ArpeAssets SOURCES ${ASSET_FILES})

juce_add_plugin(ArpeVSTPro
    PRODUCT_NAME "ArpeVST Pro"
    COMPANY_NAME "MetaGLSL"
    COMPANY_COPYRIGHT "Copyright (c) 2026 Patrick JAILLET - MetaGLSL"
    BUNDLE_ID com.metaglsl.arpevstpro
    ICON_BIG "${CMAKE_SOURCE_DIR}/Assets/Icon/icon.png"
    ICON_SMALL "${CMAKE_SOURCE_DIR}/Assets/Icon/icon.png"
    PLUGIN_MANUFACTURER_CODE Mgls
    PLUGIN_CODE Arvp
    FORMATS VST3 Standalone
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    VST3_CATEGORIES Instrument Generator
    NEEDS_CURL FALSE
    NEEDS_WEB_BROWSER FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(ArpeVSTPro PRIVATE ${APP_SOURCES})

target_compile_definitions(ArpeVSTPro PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_WASAPI=1
    JUCE_DIRECTSOUND=1
    JUCE_ASIO=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_PLUGINHOST_VST3=1)

target_link_libraries(ArpeVSTPro
    PRIVATE
        ArpeCore
        ArpeAssets
        juce::juce_audio_utils
        juce::juce_opengl
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags)

target_link_libraries(ArpeCore PRIVATE juce::juce_recommended_lto_flags)

set(ARPE_WARNINGS /W4 /WX)
target_compile_options(ArpeCore PRIVATE ${ARPE_WARNINGS})
set_source_files_properties(${APP_SOURCES} PROPERTIES COMPILE_OPTIONS "${ARPE_WARNINGS}")

option(ARPE_BUILD_TESTS "Build tests" ON)
if(ARPE_BUILD_TESTS)
    FetchContent_Declare(Catch2 GIT_REPOSITORY https://github.com/catchorg/Catch2.git GIT_TAG v3.16.1 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(Catch2)
    enable_testing()
    file(GLOB TEST_SOURCES CONFIGURE_DEPENDS Tests/*.cpp)
    add_executable(ArpeTests ${TEST_SOURCES})
    target_link_libraries(ArpeTests PRIVATE ArpeVSTPro ArpeCore Catch2::Catch2WithMain)
    target_include_directories(ArpeTests PRIVATE Source $<TARGET_PROPERTY:ArpeVSTPro,INCLUDE_DIRECTORIES>)
    target_compile_definitions(ArpeTests PRIVATE $<TARGET_PROPERTY:ArpeVSTPro,COMPILE_DEFINITIONS>
                                         ARPE_PRESET_DIR="${CMAKE_SOURCE_DIR}/Presets"
                                         ARPE_RELEASE_TWO_PRESET_DIR="${CMAKE_SOURCE_DIR}/Tests/Data/release_two_presets"
                                         ARPE_LEGACY_REFERENCE="${CMAKE_SOURCE_DIR}/Tests/Data/legacy_reference.bin"
                                         ARPE_IMPROV_CORPUS="${CMAKE_SOURCE_DIR}/Tests/Data/improv_corpus.txt"
                                         ARPE_IMPROV_METADATA="${CMAKE_SOURCE_DIR}/Tests/Data/improv_corpus_metadata.txt"
                                         ARPE_IMPROV_GATES="${CMAKE_SOURCE_DIR}/Tests/Data/improv_quality_gates.txt"
                                         ARPE_IMPROV_GENERATOR_VERSION="${PROJECT_VERSION}"
                                         ARPE_SONG_CORPUS="${CMAKE_SOURCE_DIR}/Tests/Data/song_corpus.txt"
                                         ARPE_SCHEMA_ONE_PRESET="${CMAKE_SOURCE_DIR}/Tests/Data/schema1_preset.arpepreset"
                                         ARPE_SCRIPTS_DIR="${CMAKE_SOURCE_DIR}/Scripts"
                                         ARPE_VST3_BUNDLE="$<TARGET_FILE_DIR:ArpeVSTPro>/VST3/ArpeVST Pro.vst3")
    add_dependencies(ArpeTests ArpeVSTPro_VST3)
    if(ARPE_SANITIZE_ADDRESS)
        get_filename_component(ARPE_COMPILER_DIR "${CMAKE_CXX_COMPILER}" DIRECTORY)
        set(ARPE_ASAN_RUNTIME "${ARPE_COMPILER_DIR}/clang_rt.asan_dynamic-x86_64.dll")
        if(NOT EXISTS "${ARPE_ASAN_RUNTIME}")
            message(FATAL_ERROR "AddressSanitizer runtime not found: ${ARPE_ASAN_RUNTIME}")
        endif()
        add_custom_command(TARGET ArpeTests POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different "${ARPE_ASAN_RUNTIME}" "$<TARGET_FILE_DIR:ArpeTests>")
    endif()
    include(${catch2_SOURCE_DIR}/extras/Catch.cmake)
    catch_discover_tests(ArpeTests ADD_TAGS_AS_LABELS)
endif()
