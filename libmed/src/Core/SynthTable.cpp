// The synth editor's table line insert / delete (med/SynthTable.h) and the
// synth vibrato wave.
#include "med/SynthTable.h"

namespace med {

// 0xB5EEF0
const std::array<int16_t, 32> g_synthVibratoWave = {
    0,      6393,   12539,  18204,  23170,  27245,  30273,  32137,
    32767,  32137,  30273,  27245,  23170,  18204,  12539,  6393,
    0,      -6393,  -12539, -18204, -23170, -27245, -30273, -32137,
    -32767, -32137, -30273, -27245, -23170, -18204, -12539, -6393,
};

namespace {

// MED read table[i + 1] for a JMP at i = 127 (len 128): the byte after the
// table (in a SynthSound, wfTable[0] after volTable, or currentWave's low
// byte after wfTable). That is outside this array, so a JMP in the last
// byte has no target here.
inline bool jumpAt(const SynthTableBytes& t, int i)
{
    return t[size_t(i)] == SynthVolJmp && i + 1 < SynthSound::TableLength;
}

} // namespace

// 0x4A48F0
void SynthTable::insertAt(SynthTableBytes& table, int pos, int len)
{
    if (pos <= 126) {
        for (int i = 127; i > pos; --i)
            table[size_t(i)] = table[size_t(i - 1)];
    }
    table[size_t(pos)] = 0;
    for (int i = 0; i < len; ++i) {
        if (jumpAt(table, i)) {
            uint8_t target = table[size_t(i + 1)];
            if (target >= pos && target < 0x7F)
                table[size_t(i + 1)] = uint8_t(target + 1);
        }
    }
}

// 0x4A4A00
void SynthTable::deleteAt(SynthTableBytes& table, int pos, int len)
{
    if (pos < 127) {
        for (int i = pos; i < 127; ++i)
            table[size_t(i)] = table[size_t(i + 1)];
    }
    table[127] = 0xFF;
    for (int i = 0; i < len; ++i) {
        if (jumpAt(table, i)) {
            uint8_t target = table[size_t(i + 1)];
            if (target >= pos && target < 0x7F && target != 0)
                table[size_t(i + 1)] = uint8_t(target - 1);
        }
    }
}

} // namespace med
