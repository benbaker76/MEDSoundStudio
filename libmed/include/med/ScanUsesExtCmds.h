// ScanUsesExtCmds (RTTI name; symbols.json calls it ScanFindCmd /
// ScanResultFlag): the MMD writer (io.mmd) runs it over each block to
// decide whether the block needs the extended command format.
#pragma once

#include "med/ScanBlock.h"

namespace med {

// 12 bytes, vftable 0xB5FF3C.
class ScanUsesExtCmds final : public ScanBlock {
public:
    ScanUsesExtCmds() = default;                                        // 0x49E420

    // found = true when the cell's significant argument is non-zero:
    // arg1 for cmd 0x00 / 0x0C / 0x19, arg2 for every other command.
    // (0x49E430 is not in symbols.json.)
    void visitCmd(CmdCell& cmd) override;                               // vtbl +0  0x49E430

    bool found = false;             // +8
};

// symbols.json's names for the same class.
using ScanFindCmd = ScanUsesExtCmds;
using ScanResultFlag = ScanUsesExtCmds;

} // namespace med
