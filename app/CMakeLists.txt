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
if(EXISTS ${MED_ROOT}/third_party/SDL/CMakeLists.txt)
    add_subdirectory(${MED_ROOT}/third_party/SDL ${CMAKE_BINARY_DIR}/third_party/SDL EXCLUDE_FROM_ALL)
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
if(EXISTS ${MED_ROOT}/third_party/rtmidi/CMakeLists.txt)
    add_subdirectory(${MED_ROOT}/third_party/rtmidi ${CMAKE_BINARY_DIR}/third_party/rtmidi EXCLUDE_FROM_ALL)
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

target_link_libraries(MED PRIVATE med::med SDL3::SDL3-static rtmidi Slint::Slint)

if(MSVC)
    target_compile_options(MED PRIVATE /W4 /permissive- /utf-8)
    target_compile_definitions(MED PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
else()
    target_compile_options(MED PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()
