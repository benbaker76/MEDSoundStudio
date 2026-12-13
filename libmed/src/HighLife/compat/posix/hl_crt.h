// MSVC CRT functions the HighLife sources use that other C libraries do not
// have. Force-included into the staged upstream files on non-Windows builds
// (libmed/CMakeLists.txt): some of them (sbSfzOpcode.cpp) include nothing
// but the standard headers.
#pragma once

#include <cctype>
#include <new>   // placement new[] (HighLifePlug.cpp), which MSVC's headers brought in

#ifdef __EMSCRIPTEN__
#include <string.h>   // Emscripten's C library has strlwr already
#else
inline char* strlwr(char* s)
{
    for (char* p = s; *p; ++p)
        *p = char(std::tolower(static_cast<unsigned char>(*p)));
    return s;
}
#endif
