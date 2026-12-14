// MSVC CRT functions the HighLife sources use that other C libraries do not
// have. Included by the windows.h stand-in, and force-included into the
// staged upstream files on non-MSVC builds (libmed/CMakeLists.txt): some of
// them (sbSfzOpcode.cpp) include nothing but the standard headers.
#pragma once

#include <cctype>
#include <new>   // placement new[] (HighLifePlug.cpp), which MSVC's headers brought in

#if defined(__EMSCRIPTEN__) || defined(_MSC_VER)
#include <string.h>   // Emscripten's and MSVC's C libraries have strlwr already
#else
inline char* strlwr(char* s)
{
    for (char* p = s; *p; ++p)
        *p = char(std::tolower(static_cast<unsigned char>(*p)));
    return s;
}
#endif
