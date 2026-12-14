# Stages the discoDSP HighLife engine sources libmed builds
# (third_party/highlife, a pinned submodule we do not edit) into the build
# tree, with the few mechanical edits they need to compile outside MSVC 2005
# as part of a program instead of a VST DLL. Run at configure time by
# libmed/CMakeLists.txt: highlife_stage(<out-dir> <out-var>) sets <out-var>
# to the staged .cpp files. A file is rewritten only when its staged text
# changes, so reconfiguring does not rebuild it.
#
# The edits (each checked: configure fails if the upstream text moved):
#  * #include paths: upstream writes them Windows style, with backslashes
#    and in whatever case (#include ".\highlifevoice.h",
#    "../freeverb/revmodel.hpp"); they become forward-slash paths with the
#    files' real case, so they resolve on case-sensitive file systems.
#  * Highlife.cpp: the VST DLL entry points (MAIN / VSTPluginMain and the
#    MSVC "#pragma comment(linker, /EXPORT:main=_VSTPluginMain)") are cut;
#    the pragma does not link on 64-bit Windows and nothing calls them.
#  * Highlife.h / .cpp: the window procedures return LRESULT instead of
#    LONG, so they convert to WNDPROC on 64-bit Windows too.
#  * HighLifeVoice.h: "hlf_Zone& hlf_Zone::assign(" declared inside the
#    class (an extra qualification only old MSVC accepted) loses the
#    "hlf_Zone::".
#  * HighLifeWav.cpp / HighLifeAkp.cpp: "unsigned long" (the RIFF chunk
#    words written, the Akai records read whole) becomes uint32_t, the
#    4 bytes it was on 32-bit Windows (8 on 64-bit Linux and macOS).
#  * DDSP/DDSPRiffWave.h: its RIFF records' long / unsigned long fields
#    become int32_t / uint32_t (the WAV export writes them whole).
#  * DDSP/DDSPGuiFileDialog.cpp is not staged: libmed has its own
#    (src/HighLife/HighLifeFileDialog.cpp, the program's file dialog).
#  * MemStream/jxdef.h is not staged: libmed/src/HighLife/compat/common has
#    a replacement (its MSVC x86 inline-assembly _rdtsc does not compile).
#
# The files HighLife's project lists that are missing from the submodule
# (HighLifeDefines.h, HighLifeBank/Program/Zone/Sample.cpp, sbSoundBuf.h,
# sbFileName, sbTrace, hiir) are reconstructed in libmed/src/HighLife.

set(_HL_UPSTREAM_FILES
    # engine
    Highlife/Highlife.h
    Highlife/Highlife.cpp
    Highlife/HighLifeVoice.h
    Highlife/HighLifeVoice.cpp
    Highlife/HighLifeEnvelope.h
    Highlife/HighLifeEnvelope.cpp
    Highlife/HighLifeFilter.h
    Highlife/HighLifeFilter.cpp
    Highlife/HighLifeLfo.h
    Highlife/HighLifeLfo.cpp
    Highlife/HighLifeFx.h
    Highlife/HighLifeParameters.cpp
    Highlife/HighLifePlug.cpp
    Highlife/HighLifeRaw.cpp
    Highlife/HighLifeSampleEdit.cpp
    Highlife/HighLifeTool.cpp
    # the editor (MED's HighLife Editor window), drawn through libmed's
    # windows.h (src/HighLife/HighLifeWin32.cpp)
    Highlife/HighLifeEditor.h
    Highlife/HighLifeEditor.cpp
    Highlife/HighLifeGui.cpp
    Highlife/HighLifeGuiPaint.cpp
    Highlife/resource.h
    # the editor's .wav export and Akai program import
    Highlife/HighLifeWav.cpp
    Highlife/HighLifeAkp.cpp
    # sfz import (parser; the import itself needs a file dialog)
    Highlife/HighLifeSfz.cpp
    Highlife/sbSfzParser.h
    Highlife/sbSfzParser.cpp
    Highlife/sbSfzOpcode.h
    Highlife/sbSfzOpcode.cpp
    # DSP and helpers
    DDSP/DDSPAllpassDelay.h
    DDSP/DDSPAllpassDelay.cpp
    DDSP/DDSPPhaser.h
    DDSP/DDSPPhaser.cpp
    DDSP/DDSPGuiMenu.h
    DDSP/DDSPGuiMenu.cpp
    DDSP/DDSPGuiFileDialog.h
    DDSP/DDSPRiffWave.h
    Freeverb/allpass.hpp
    Freeverb/allpass.cpp
    Freeverb/comb.hpp
    Freeverb/comb.cpp
    Freeverb/revmodel.hpp
    Freeverb/revmodel.cpp
    Freeverb/tuning.h
    MemStream/jxstream.h
)

# Replaces <from> by <to> in <var>; fails when <from> is not there.
function(_hl_replace var file from to)
    string(FIND "${${var}}" "${from}" _pos)
    if(_pos EQUAL -1)
        message(FATAL_ERROR "HighLifePatch.cmake: '${from}' not found in ${file}; upstream changed, update the patch")
    endif()
    string(REPLACE "${from}" "${to}" _out "${${var}}")
    set(${var} "${_out}" PARENT_SCOPE)
endfunction()

function(highlife_stage out_dir out_sources)
    set(_src ${MED_THIRD_PARTY}/highlife)
    if(NOT EXISTS ${_src}/Highlife/Highlife.cpp)
        message(FATAL_ERROR "third_party/highlife is empty -- run: git submodule update --init")
    endif()

    # Real names of every upstream file and folder, by lower case.
    file(GLOB_RECURSE _all RELATIVE ${_src} ${_src}/*)
    set(_names "")
    foreach(_f IN LISTS _all)
        string(REPLACE "/" ";" _parts "${_f}")
        foreach(_p IN LISTS _parts)
            string(TOLOWER "${_p}" _lp)
            set(_real_${_lp} "${_p}")
        endforeach()
    endforeach()

    set(_sources "")
    foreach(_rel IN LISTS _HL_UPSTREAM_FILES)
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${_src}/${_rel})
        file(READ ${_src}/${_rel} _text)

        # #include "..." paths: forward slashes, real case.
        string(REGEX MATCHALL "#include[ \t]*\"[^\"]*\"" _incs "${_text}")
        list(REMOVE_DUPLICATES _incs)
        foreach(_inc IN LISTS _incs)
            string(REGEX REPLACE "#include[ \t]*\"([^\"]*)\"" "\\1" _path "${_inc}")
            string(REPLACE "\\" "/" _fixed "${_path}")
            string(REGEX REPLACE "^\\./" "" _fixed "${_fixed}")
            string(REPLACE "/" ";" _parts "${_fixed}")
            set(_out "")
            foreach(_p IN LISTS _parts)
                string(TOLOWER "${_p}" _lp)
                if(NOT _p STREQUAL ".." AND DEFINED _real_${_lp})
                    list(APPEND _out "${_real_${_lp}}")
                else()
                    list(APPEND _out "${_p}")
                endif()
            endforeach()
            list(JOIN _out "/" _fixed)
            if(NOT _fixed STREQUAL _path)
                string(REPLACE "${_inc}" "#include \"${_fixed}\"" _text "${_text}")
            endif()
        endforeach()

        if(_rel STREQUAL "Highlife/Highlife.cpp")
            set(_pragma "#pragma comment (linker, \"/EXPORT:main=_VSTPluginMain\")")
            string(FIND "${_text}" "extern \"C\" __declspec(dllexport) AEffect *MAIN" _a)
            string(FIND "${_text}" "${_pragma}" _b)
            if(_a EQUAL -1 OR _b EQUAL -1 OR _b LESS _a)
                message(FATAL_ERROR "HighLifePatch.cmake: VST entry points not found in ${_rel}; update the patch")
            endif()
            string(LENGTH "${_pragma}" _plen)
            math(EXPR _b "${_b} + ${_plen}")
            string(SUBSTRING "${_text}" 0 ${_a} _head)
            string(SUBSTRING "${_text}" ${_b} -1 _tail)
            set(_text "${_head}// (libmed: VST DLL entry points removed by cmake/HighLifePatch.cmake)\n${_tail}")
        endif()
        if(_rel STREQUAL "Highlife/Highlife.cpp" OR _rel STREQUAL "Highlife/Highlife.h")
            _hl_replace(_text ${_rel} "LONG WINAPI WindowProc(" "LRESULT WINAPI WindowProc(")
            _hl_replace(_text ${_rel} "LONG WINAPI PluginWindowProc(" "LRESULT WINAPI PluginWindowProc(")
        elseif(_rel STREQUAL "Highlife/HighLifeVoice.h")
            _hl_replace(_text ${_rel} "hlf_Zone& hlf_Zone::assign(" "hlf_Zone& assign(")
        elseif(_rel STREQUAL "DDSP/DDSPRiffWave.h")
            # the RIFF records HighLifeWav.cpp writes: 32-bit fields
            _hl_replace(_text ${_rel} "#pragma once" "#pragma once\n#include <cstdint>")
            _hl_replace(_text ${_rel} "unsigned long" "uint32_t")
            string(REGEX REPLACE "([^a-zA-Z_])long " "\\1int32_t " _text "${_text}")
        elseif(_rel STREQUAL "Highlife/HighLifeWav.cpp" OR _rel STREQUAL "Highlife/HighLifeAkp.cpp")
            _hl_replace(_text ${_rel} "unsigned long" "uint32_t")   # (replaces every one)
        endif()

        set(_dst ${out_dir}/${_rel})
        set(_old "")
        if(EXISTS ${_dst})
            file(READ ${_dst} _old)
        endif()
        if(NOT _old STREQUAL _text)
            file(WRITE ${_dst} "${_text}")
        endif()
        if(_rel MATCHES "\\.cpp$")
            list(APPEND _sources ${_dst})
        endif()
    endforeach()
    set(${out_sources} ${_sources} PARENT_SCOPE)
endfunction()

# HighLife's editor bitmaps (Highlife.rc's BITMAP resources, ids from
# resource.h) as a C++ table for libmed's LoadBitmap
# (src/HighLife/HighLifeWin32.cpp): writes <out_file>, only when it changes.
function(highlife_bitmaps out_file)
    set(_src ${MED_THIRD_PARTY}/highlife/Highlife)
    file(READ ${_src}/Highlife.rc _rc)
    file(READ ${_src}/resource.h _res)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${_src}/Highlife.rc ${_src}/resource.h)
    string(REGEX MATCHALL "IDB_[A-Z0-9_]+[ \t]+BITMAP[ \t]+\"[^\"]+\"" _entries "${_rc}")
    set(_arrays "")
    set(_table "")
    set(_n 0)
    foreach(_e IN LISTS _entries)
        string(REGEX REPLACE "^(IDB_[A-Z0-9_]+)[ \t]+BITMAP[ \t]+\"([^\"]+)\"$" "\\1;\\2" _pair "${_e}")
        list(GET _pair 0 _name)
        list(GET _pair 1 _file)
        string(REGEX MATCH "#define[ \t]+${_name}[ \t]+([0-9]+)" _m "${_res}")
        if(NOT _m)
            message(FATAL_ERROR "HighLifePatch.cmake: ${_name} has no id in resource.h")
        endif()
        set(_id ${CMAKE_MATCH_1})
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${_src}/${_file})
        file(READ ${_src}/${_file} _hex HEX)
        string(LENGTH "${_hex}" _len)
        math(EXPR _bytes "${_len} / 2")
        string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," _hex "${_hex}")
        string(APPEND _arrays "static const unsigned char kBmp${_n}[] = {${_hex}};\n")
        string(APPEND _table "    {${_id}, kBmp${_n}, ${_bytes}},   // ${_name} ${_file}\n")
        math(EXPR _n "${_n} + 1")
    endforeach()
    set(_text "// Generated by cmake/HighLifePatch.cmake (highlife_bitmaps) from\n// third_party/highlife/Highlife: Highlife.rc's bitmaps. Do not edit.\n#include <cstddef>\n\nnamespace med::hlres {\n\nstruct Bitmap {\n    int id;\n    const unsigned char* data;\n    size_t size;\n};\n\n${_arrays}\nextern const Bitmap kBitmaps[] = {\n${_table}};\nextern const size_t kNumBitmaps = ${_n};\n\n} // namespace med::hlres\n")
    set(_old "")
    if(EXISTS ${out_file})
        file(READ ${out_file} _old)
    endif()
    if(NOT _old STREQUAL _text)
        file(WRITE ${out_file} "${_text}")
    endif()
endfunction()
