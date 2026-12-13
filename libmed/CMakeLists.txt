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
if(NOT EXISTS ${PROJECT_SOURCE_DIR}/third_party/minimp3/minimp3.h)
    message(FATAL_ERROR "third_party/minimp3 is empty -- run: git submodule update --init")
endif()
target_include_directories(med SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/third_party/minimp3)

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
