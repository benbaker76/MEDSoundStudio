// MSVC CRT string helpers MED's config / MIDI text readers used
// (_stricmp 0x4DE3F4, _strnicmp 0x4DDA4F, toupper 0x4DFF90), in the "C"
// locale: ASCII case folding only.
#pragma once

#include <cstddef>

namespace med::ascii {

inline int lower(int c) { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }
inline int upper(int c) { return (c >= 'a' && c <= 'z') ? c - 32 : c; }

// _strnicmp
inline int strnicmp(const char* a, const char* b, size_t n)
{
    for (size_t i = 0; i < n; ++i) {
        int ca = lower(static_cast<unsigned char>(a[i]));
        int cb = lower(static_cast<unsigned char>(b[i]));
        if (ca != cb)
            return ca - cb;
        if (ca == 0)
            return 0;
    }
    return 0;
}

// _stricmp
inline int stricmp(const char* a, const char* b)
{
    for (;; ++a, ++b) {
        int ca = lower(static_cast<unsigned char>(*a));
        int cb = lower(static_cast<unsigned char>(*b));
        if (ca != cb)
            return ca - cb;
        if (ca == 0)
            return 0;
    }
}

} // namespace med::ascii
