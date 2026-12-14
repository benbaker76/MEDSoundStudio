cmake_minimum_required(VERSION 3.24)

# MED SoundStudio 2, ported from the decompiled MED.exe (docs/PLAN.md).
project(MEDSoundStudio VERSION 2.1.0 LANGUAGES C CXX)

# The pinned submodules (SDL, rtmidi, highlife, minimp3). A git worktree has
# none checked out: point this at a checkout that has them.
# The web build: MED's code throws and catches (OM_Error ...), and Slint is
# built with wasm exceptions; without this flag catch blocks never run.
if(EMSCRIPTEN)
    add_compile_options(-fwasm-exceptions)
    add_link_options(-fwasm-exceptions)
endif()

set(MED_THIRD_PARTY ${PROJECT_SOURCE_DIR}/third_party CACHE PATH "Where the third_party submodules are")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

option(MED_BUILD_APP "Build the application (SDL3, OpenGL, Slint, RtMidi)" ON)
option(MED_BUILD_TESTS "Build libmed's tests" ${PROJECT_IS_TOP_LEVEL})

# libmed: song model, player, mixer, synth sounds, edit operations, file
# formats, config, MIDI and VST-host logic. No UI, no audio/MIDI device.
if(MED_BUILD_TESTS)
    enable_testing()
endif()
add_subdirectory(libmed)

if(MED_BUILD_APP)
    add_subdirectory(app)
endif()

# The VST plugins MED shipped, rebuilt 64-bit (plugins/README.md); not for
# the web, which hosts no plugins.
option(MED_BUILD_PLUGINS "Build the rebuilt VST plugins (Freeverb2, W1 Limiter)" ON)
if(MED_BUILD_PLUGINS AND NOT EMSCRIPTEN)
    add_subdirectory(plugins)
endif()
