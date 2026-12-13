file(GLOB_RECURSE MED_LIB_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/*.h
    ${CMAKE_CURRENT_SOURCE_DIR}/include/med/*.h)

add_library(med STATIC ${MED_LIB_SOURCES})
add_library(med::med ALIAS med)
target_include_directories(med
    PUBLIC  ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)

# minimp3 (header-only, CC0): HighLife's .mp3 sample import (med/Mp3Decoder.h).
if(NOT EXISTS ${MED_THIRD_PARTY}/minimp3/minimp3.h)
    message(FATAL_ERROR "third_party/minimp3 is empty -- run: git submodule update --init")
endif()
target_include_directories(med SYSTEM PRIVATE ${MED_THIRD_PARTY}/minimp3)

# ancient (third_party/ancient, BSD-2-Clause, Teemu Suutari): unpacks the
# Amiga-packed songs MED refused (XPK, PowerPacker, SFHD/SFCD) in
# SongLoader. Its own warnings off.
if(NOT EXISTS ${MED_THIRD_PARTY}/ancient/api/ancient/ancient.hpp)
    message(FATAL_ERROR "third_party/ancient is empty -- run: git submodule update --init")
endif()
file(GLOB MED_ANCIENT_SOURCES CONFIGURE_DEPENDS
    ${MED_THIRD_PARTY}/ancient/src/*.cpp ${MED_THIRD_PARTY}/ancient/src/common/*.cpp)
add_library(ancient OBJECT ${MED_ANCIENT_SOURCES})
target_include_directories(ancient PRIVATE ${MED_THIRD_PARTY}/ancient/api ${MED_THIRD_PARTY}/ancient/api/ancient ${MED_THIRD_PARTY}/ancient/src)
target_compile_definitions(ancient PRIVATE ANCIENT_API=)
set_target_properties(ancient PROPERTIES CXX_STANDARD 17)
if(MSVC)
    target_compile_options(ancient PRIVATE /W0 /utf-8)
else()
    target_compile_options(ancient PRIVATE -w)
endif()
target_sources(med PRIVATE $<TARGET_OBJECTS:ancient>)
target_include_directories(med SYSTEM PRIVATE ${MED_THIRD_PARTY}/ancient/api)
target_compile_definitions(med PRIVATE ANCIENT_API=)

# discoDSP HighLife (third_party/highlife, BSD): the sampler engine behind
# med/HighLife.h. Its sources are staged into the build tree with mechanical
# include-path fixes (cmake/HighLifePatch.cmake) and compiled here with
# warnings off; libmed's own HighLife files (src/HighLife: the missing
# upstream pieces, the VST SDK / Win32 stand-ins, the adapter) are part of
# med and warning-checked like the rest.
include(${PROJECT_SOURCE_DIR}/cmake/HighLifePatch.cmake)
set(MED_HL_STAGE ${CMAKE_CURRENT_BINARY_DIR}/highlife)
highlife_stage(${MED_HL_STAGE} MED_HL_SOURCES)
set(MED_HL_INCLUDES
    ${CMAKE_CURRENT_SOURCE_DIR}/src/HighLife/compat/common
    ${MED_HL_STAGE}/Highlife
    ${MED_HL_STAGE}/DDSP
    ${MED_HL_STAGE}/Freeverb
    ${MED_HL_STAGE}/MemStream)
if(NOT WIN32)
    # windows.h stand-in (types and no-op calls) for non-Windows builds.
    list(PREPEND MED_HL_INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}/src/HighLife/compat/posix)
endif()
add_library(highlife OBJECT ${MED_HL_SOURCES})
target_include_directories(highlife PRIVATE ${MED_HL_INCLUDES} ${CMAKE_CURRENT_SOURCE_DIR}/src)
if(MSVC)
    # /std:c++20 implies /permissive-; the 2009 MSVC code needs the old rules.
    target_compile_options(highlife PRIVATE /W0 /utf-8 /permissive)
    target_compile_definitions(highlife PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
else()
    target_compile_options(highlife PRIVATE -w -fno-strict-aliasing)
endif()
if(NOT WIN32)
    target_compile_options(highlife PRIVATE -include ${CMAKE_CURRENT_SOURCE_DIR}/src/HighLife/compat/posix/hl_crt.h)
endif()
target_sources(med PRIVATE $<TARGET_OBJECTS:highlife>)
target_include_directories(med SYSTEM PRIVATE ${MED_HL_INCLUDES})
if(WIN32)
    # HighLife's (unopened) editor, menus and file dialogs.
    target_link_libraries(med PUBLIC user32 gdi32 comdlg32)
endif()

if(MSVC)
    target_compile_options(med PRIVATE /W4 /permissive- /utf-8)
    target_compile_definitions(med PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
else()
    target_compile_options(med PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()

# medcli: load / render / dump, headless (the golden checks against MED.exe).
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tools/medcli.cpp)
    add_executable(medcli tools/medcli.cpp)
    target_link_libraries(medcli PRIVATE med::med)
endif()

# Tests (MED_BUILD_TESTS).
if(MED_BUILD_TESTS)
    # HighLife adapter: mp3 zone + render, chunk round trip, MED's chunk layout.
    add_executable(highlife_test tests/highlife_test.cpp)
    target_link_libraries(highlife_test PRIVATE med::med)
    target_include_directories(highlife_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_compile_definitions(highlife_test PRIVATE
        MED_HILIFE_SOUNDS="${PROJECT_SOURCE_DIR}/../MED Soundstudio/HiLifeSounds")
    if(MSVC)
        target_compile_options(highlife_test PRIVATE /W4 /utf-8)
    else()
        target_compile_options(highlife_test PRIVATE -Wall -Wextra)
    endif()
    add_test(NAME highlife COMMAND highlife_test)
endif()
