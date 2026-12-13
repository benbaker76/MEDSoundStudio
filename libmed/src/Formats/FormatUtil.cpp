#include "Formats/FormatUtil.h"

#include "med/AppState.h"
#include "med/Player.h"

#include <cstring>

namespace med::fmt {

namespace {

// CP437 0x80..0xFF as Windows-1252, the best-fit mapping OemToCharBuffA
// applies (box drawing and Greek letters fall back to ASCII look-alikes).
constexpr uint8_t kCp437To1252[128] = {
    0xC7, 0xFC, 0xE9, 0xE2, 0xE4, 0xE0, 0xE5, 0xE7, 0xEA, 0xEB, 0xE8, 0xEF, 0xEE, 0xEC, 0xC4, 0xC5,  // 80
    0xC9, 0xE6, 0xC6, 0xF4, 0xF6, 0xF2, 0xFB, 0xF9, 0xFF, 0xD6, 0xDC, 0xA2, 0xA3, 0xA5, 'P',  0x83,  // 90
    0xE1, 0xED, 0xF3, 0xFA, 0xF1, 0xD1, 0xAA, 0xBA, 0xBF, 0xAC, 0xAC, 0xBD, 0xBC, 0xA1, 0xAB, 0xBB,  // A0
    0xA6, 0xA6, 0xA6, 0xA6, 0xA6, 0xA6, 0xA6, '+',  '+',  0xA6, 0xA6, '+',  '+',  '+',  '+',  '+',   // B0
    '+',  '-',  '-',  '+',  '-',  '+',  0xA6, 0xA6, '+',  '+',  '-',  '-',  0xA6, '-',  '+',  '-',   // C0
    '-',  '-',  '-',  '+',  '+',  '+',  '+',  '+',  '+',  '+',  '+',  0xA6, '_',  0xA6, 0xA6, 0xAF,  // D0
    'a',  0xDF, 'G',  'p',  'S',  's',  0xB5, 't',  'F',  'T',  'O',  'd',  '8',  'f',  'e',  'n',   // E0
    '=',  0xB1, '=',  '=',  '(',  ')',  0xF7, '~',  0xB0, 0xB7, 0xB7, 'v',  'n',  0xB2, 0xA6, 0xA0,  // F0
};

} // namespace

void oemToAnsi(char* s, size_t n)
{
    for (size_t i = 0; i < n; ++i) {
        const auto c = uint8_t(s[i]);
        if (c >= 0x80)
            s[i] = char(kCp437To1252[c - 0x80]);
    }
}

std::string fixedString(const char* s, size_t n)
{
    size_t len = 0;
    while (len < n && s[len])
        ++len;
    return std::string(s, len);
}

const Mixer& noteTableMixer()
{
    if (app().player)
        return *app().player;
    static Player fallback;
    return fallback;
}

} // namespace med::fmt
