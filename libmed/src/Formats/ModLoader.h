// ProTracker MOD import (0x482B40, 0x483EF0).
#pragma once

#include <cstdint>

namespace med {

class Block;
class MFile;
class Song;

// MOD sample header, 30 bytes, read with MFile::readStruct("WBBWW") after
// the 22-byte name.
#pragma pack(push, 1)
struct MODsampleHeader {
    char name[22];               // +0
    uint16_t lengthWords;        // +22 BE on disk
    uint8_t finetune;            // +24
    uint8_t volume;              // +25
    uint16_t repeatStartWords;   // +26
    uint16_t repeatLenWords;     // +28
};
#pragma pack(pop)
static_assert(sizeof(MODsampleHeader) == 30);

class ModLoader {
public:
    // 0x483EF0 (MED: loadMOD(Song*, FileReader*, HWND progressWnd, int
    // numChannels); the HWND was only UpdateWindow'd). Status message 302
    // while loading; 20-byte title, 31 sample headers, song length, 128
    // orders, file size check (OM_Error_File 240), reset song, blocks of 64
    // lines x numChannels, samples (8-bit signed).
    static void load(Song& song, MFile& f, int numChannels);

    // 0x482B40: 64 rows of one MOD pattern (4 bytes per cell, numTracks
    // cells per row) into `blk`: period -> note through periodTable (+24
    // octave offset), instrument with its high bits, effects mapped to MED
    // commands (4 -> 0x14 vibrato, D -> 0x1D with decimal argument, Cxx ->
    // 0x0C, Fxx <= 0x20 -> 0x09 else 0x0F, 9xx -> 0x19 ...).
    static void convertPattern(const uint8_t* modPattern, Block& blk);

    // g_modPeriodTable 0xD54AB0: ProTracker periods (36 notes + 0), in the .cpp.
    static const uint16_t periodTable[];
};

} // namespace med
