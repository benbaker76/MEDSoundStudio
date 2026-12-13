#include "med/StringUtil.h"

#include <cctype>
#include <cstdint>

namespace med {

// 0x487BF0. The arithmetic is done in uint32 so that the wrap MED's int had
// is defined here.
int parseIntDecOrHex(std::string_view s)
{
    // MED read a NUL-terminated string: past the end reads as '\0'.
    auto at = [&s](size_t i) -> char { return i < s.size() ? s[i] : '\0'; };

    uint32_t v = 0;
    size_t p = 0;
    if (at(0) == '0' && (at(1) == 'x' || at(1) == 'X')) {
        p = 2;
        while (std::isxdigit(static_cast<unsigned char>(at(p)))) {
            char c = at(p);
            v *= 16;
            if (c >= '0' && c <= '9')
                v += uint32_t(c - '0');
            else if (c >= 'A' && c <= 'F')
                v += uint32_t(c - 55);
            else if (c >= 'a' && c <= 'f')
                v += uint32_t(c - 87);
            ++p;
        }
        return int(v);
    }

    bool neg = false;
    if (at(0) == '-') {
        ++p;
        neg = true;
    }
    for (char c = at(p); c >= '0' && c <= '9'; c = at(++p))
        v = uint32_t(c) + 10u * v - 48u;
    return neg ? int(0u - v) : int(v);
}

} // namespace med
