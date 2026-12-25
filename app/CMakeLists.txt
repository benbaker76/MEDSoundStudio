# The application: an SDL3 window with an OpenGL context, Slint drawn into it
# with Slint's software renderer (app/src/platform/SdlSlintPlatform), MED's
# GDI-drawn windows (tracker, sample editor, synth waveform) drawn with OpenGL
# and MSDF text, audio through SDL3 and MIDI through RtMidi. As Vortex Tracker 3.

set(MED_ROOT ${PROJECT_SOURCE_DIR})
include(FetchContent)

# ---------------------------------------------------------------------------
# SDL3 and RtMidi: third_party/ when present (same pins as Vortex Tracker 3),
# else fetched at those pins.
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_DISABLE_INSTALL ON CACHE BOOL "" FORCE)
set(SDL_X11_XTEST OFF CACHE BOOL "" FORCE)
if(EXISTS ${MED_THIRD_PARTY}/SDL/CMakeLists.txt)
    add_subdirectory(${MED_THIRD_PARTY}/SDL ${CMAKE_BINARY_DIR}/third_party/SDL EXCLUDE_FROM_ALL)
else()
    FetchContent_Declare(SDL3 GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
        GIT_TAG 4a17e772ea9a4ff77dd10fa6ea6f45fc6731eb01 EXCLUDE_FROM_ALL)
    FetchContent_MakeAvailable(SDL3)
endif()

set(RTMIDI_BUILD_STATIC_LIBS ON CACHE BOOL "" FORCE)
set(RTMIDI_BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(RTMIDI_BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(RTMIDI_API_JACK OFF CACHE BOOL "" FORCE)
if(EXISTS ${MED_THIRD_PARTY}/rtmidi/CMakeLists.txt)
    add_subdirectory(${MED_THIRD_PARTY}/rtmidi ${CMAKE_BINARY_DIR}/third_party/rtmidi EXCLUDE_FROM_ALL)
    if(EMSCRIPTEN)
        # RtMidi's CMake knows no Emscripten; its Web MIDI backend is behind this
        target_compile_definitions(rtmidi PRIVATE __WEB_MIDI_API__)
    endif()
else()
    FetchContent_Declare(rtmidi GIT_REPOSITORY https://github.com/thestk/rtmidi.git
        GIT_TAG 7e31b5bfcc9350058fbaf81d62a8eb39dd29c5f7 EXCLUDE_FROM_ALL)
    FetchContent_MakeAvailable(rtmidi)
endif()

include(${MED_ROOT}/cmake/Slint.cmake)

# ---------------------------------------------------------------------------
file(GLOB_RECURSE MED_APP_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/*.h)

add_executable(MED WIN32 MACOSX_BUNDLE ${MED_APP_SOURCES})
target_include_directories(MED PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/resources)
target_compile_definitions(MED PRIVATE MED_VERSION="${PROJECT_VERSION}")

set_property(GLOBAL PROPERTY SLINT_STYLE fluent)
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/ui/main.slint)
    slint_target_sources(MED ui/main.slint)
endif()

# MED's help (app/data/help: the CHMs converted to HTML and MED's own
# pages), beside the program; the Help menu opens it in the browser.
# Copied on every build (not only when MED relinks), so a regenerated help
# (tools/modernize_help.py) arrives.
add_custom_target(med_help ALL
    COMMAND ${CMAKE_COMMAND} -E rm -rf "$<TARGET_FILE_DIR:MED>/help"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/data/help" "$<TARGET_FILE_DIR:MED>/help"
    COMMENT "MED's help beside the program" VERBATIM)

# File > Open Demo Song: app/data/demos (demos.txt and the songs, which stay
# out of the repository until their composers agree) beside the program.
add_custom_target(med_demos ALL
    COMMAND ${CMAKE_COMMAND} -E rm -rf "$<TARGET_FILE_DIR:MED>/demos"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/data/demos" "$<TARGET_FILE_DIR:MED>/demos"
    COMMENT "MED's demo songs beside the program" VERBATIM)

# The executable's icon, as each system wants it (tools/make_app_icon.py
# makes them from art/med-icon.svg). The window icon at run time is
# app/resources/WindowIcon.h, set with SDL_SetWindowIcon.
if(WIN32)
    set(MED_ICO "${CMAKE_CURRENT_SOURCE_DIR}/platform/windows/MED.ico")
    configure_file(platform/windows/MED.rc.in "${CMAKE_CURRENT_BINARY_DIR}/MED.rc" @ONLY)
    target_sources(MED PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/MED.rc")
    # CMake doesn't scan .rc files: the icon in the build graph, or it's never rebuilt
    set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/MED.rc" PROPERTIES OBJECT_DEPENDS "${MED_ICO}")
elseif(EMSCRIPTEN)
    # WebGL 2, the page (shell, IndexedDB, Web Audio, Web MIDI): app/web
    include(${CMAKE_CURRENT_SOURCE_DIR}/web/MedWeb.cmake)
elseif(APPLE)
    set(MED_ICNS "${CMAKE_CURRENT_SOURCE_DIR}/platform/macos/MED.icns")
    target_sources(MED PRIVATE "${MED_ICNS}")
    set_source_files_properties("${MED_ICNS}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties(MED PROPERTIES MACOSX_BUNDLE_ICON_FILE MED.icns)
endif()

target_link_libraries(MED PRIVATE med::med SDL3::SDL3-static rtmidi Slint::Slint)

if(MSVC)
    # Slint's generated C++ (thousands of C4244 / C4060 at /W4): not ours to fix
    get_target_property(_med_sources MED SOURCES)
    foreach(_src IN LISTS _med_sources)
        if(_src MATCHES "slint_generated_")
            set_source_files_properties(${_src} PROPERTIES COMPILE_OPTIONS "/w")
        endif()
    endforeach()
    target_compile_options(MED PRIVATE /W4 /permissive- /utf-8)
    # NOUSER: winuser.h (which SDL's GL header pulls in) defines IDOK,
    # MB_OK, BN_CLICKED, MessageBox ... as macros, the names the dialog ports
    # use for MED's own constants. The one file that needs the user API
    # (vst/NativeWindow.cpp) undefines it.
    target_compile_definitions(MED PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX WIN32_LEAN_AND_MEAN NOUSER)
else()
    target_compile_options(MED PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()

# MIDI clock in through a loopback port and the audio device (by hand: it
# needs a port such as loopMIDI's, so it is not a CTest test).
if(NOT EMSCRIPTEN)
    add_executable(midiport_test EXCLUDE_FROM_ALL tests/midiport_test.cpp src/midi/RtMidiDevices.cpp src/audio/AudioDevice.cpp)
    target_include_directories(midiport_test PRIVATE src)
    target_link_libraries(midiport_test PRIVATE med::med SDL3::SDL3-static rtmidi)
    if(MSVC)
        target_compile_options(midiport_test PRIVATE /W4 /permissive- /utf-8)
        target_compile_definitions(midiport_test PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX WIN32_LEAN_AND_MEAN)
    endif()
endif()
