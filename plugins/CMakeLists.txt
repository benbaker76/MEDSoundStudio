# The VST 2 plugins MED SoundStudio shipped (32-bit Windows only), rebuilt
# as 64-bit plugins for Windows, Linux and macOS from what is free to
# rebuild (README.md in this folder). Built on libmed's own AEffect
# declarations (plugins/common/Vst2Plugin.h), into the VST folder beside the
# program, which MED always scans (<program folder>/VST).

if(APPLE)
    set(MED_VST_DIR "${CMAKE_BINARY_DIR}/app/MED.app/Contents/MacOS/VST")
else()
    set(MED_VST_DIR "${CMAKE_BINARY_DIR}/app/VST")
endif()

# med_vst2_plugin(<target> <file name, as MED knows the plugin> <sources...>)
function(med_vst2_plugin target name)
    add_library(${target} MODULE ${ARGN})
    target_include_directories(${target} PRIVATE ${PROJECT_SOURCE_DIR}/libmed/src)
    set_target_properties(${target} PROPERTIES
        OUTPUT_NAME "${name}"
        PREFIX ""
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON
        LIBRARY_OUTPUT_DIRECTORY "${MED_VST_DIR}")
    if(APPLE)
        # Name.vst/Contents/MacOS/Name
        set_target_properties(${target} PROPERTIES BUNDLE TRUE BUNDLE_EXTENSION vst
            MACOSX_BUNDLE_BUNDLE_NAME "${name}")
    elseif(WIN32)
        set_target_properties(${target} PROPERTIES SUFFIX ".dll")
    else()
        set_target_properties(${target} PROPERTIES SUFFIX ".so")
    endif()
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /utf-8)
        target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
        # the C runtime inside: a plugin folder copied elsewhere still loads
        set_property(TARGET ${target} PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra)
    endif()
    if(TARGET MED)
        add_dependencies(MED ${target})
    endif()
endfunction()

med_vst2_plugin(vst_freeverb2 "Freeverb2" freeverb2/Freeverb2.cpp)
med_vst2_plugin(vst_w1limiter "George Yohng's W1 Limiter" w1limiter/W1Limiter.cpp)
if(MSVC)
    # w1fastlimiter.h (George Yohng's, vendored unchanged) keeps local copies of its members
    target_compile_options(vst_w1limiter PRIVATE /wd4458)
endif()
