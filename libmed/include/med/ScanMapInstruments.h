// ScanMapInstruments: renumbers instruments in note cells through a table
// (Song's compact-instruments and sub-song import, core.song).
#pragma once

#include "med/ScanBlock.h"

#include <cstdint>

namespace med {

// 12 bytes, vftable 0xB5C3B8.
class ScanMapInstruments final : public ScanSong {
public:
    // map[old - 1] is the new 0-based slot; only its low byte is used.
    explicit ScanMapInstruments(const int32_t* map) : map(map) {}       // 0x4397F0

    // instr = uint8_t(map[instr - 1]) + 1 for a non-zero instrument byte.
    void visitNote(NoteCell& note) override;                            // vtbl +4  0x439810

    const int32_t* map = nullptr;   // +8 not owned (63 entries)
};

} // namespace med
