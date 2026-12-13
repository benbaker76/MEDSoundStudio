// Small helpers shared by io.formats' loaders (private to src/Formats/).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace med {

class Mixer;
class Sample;

namespace fmt {

// The store every MED loader inlines after Sample::detach (see
// Sample::setSample 0x4302D0): clamp to -32767..32767, keep only the high
// byte for an 8-bit sample.
inline int16_t sampleValue(int v, bool is16Bit)
{
    if (v > 0x7FFF)
        v = 0x7FFF;
    else if (v < -32767)
        v = -32767;
    if (!is16Bit)
        v &= 0xFF00;
    return int16_t(v);
}

// OemToCharBuffA (code page 437 -> Windows-1252, Windows' best fit) for the
// S3M / IT titles, sample names and the IT song message. Bytes < 0x80 are
// unchanged.
void oemToAnsi(char* s, size_t n);

// A string from a fixed-size, possibly unterminated field: up to the first
// NUL within n bytes.
std::string fixedString(const char* s, size_t n);

// The mixer whose note-frequency table Mixer::freqToNote reads (MED:
// g_app+1600, the Player). When the program has not created its player
// yet a private one is used: the table depends on nothing else.
const Mixer& noteTableMixer();

} // namespace fmt
} // namespace med
