// ScanInstrsUsed: marks every instrument a note cell refers to. Used by
// Song's remove-unused / compact-instruments and sub-song import
// (core.song) and by the MMD3 writer (io.mmd).
#pragma once

#include "med/ScanBlock.h"

#include <array>

namespace med {

// 72 bytes, vftable 0xB5C394. No constructor of its own in MED.exe: the
// callers set the vftable and clear `used` inline.
class ScanInstrsUsed final : public ScanSong {
public:
    // used[instr - 1] = true for a non-zero instrument byte.
    void visitNote(NoteCell& note) override;                            // vtbl +4  0x4397D0

    std::array<bool, 64> used{};    // +8 index instrument number - 1 (63 used)
};

} // namespace med
