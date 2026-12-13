// ScanConvertOldVolToNew: MMD loader post-conversion of old-style volume
// commands (io.mmd, run per track with scanRange).
#pragma once

#include "med/ScanBlock.h"

namespace med {

// 12 bytes, vftable 0xB5E658 (a ScanBlock, not a ScanSong).
class ScanConvertOldVolToNew final : public ScanBlock {
public:
    explicit ScanConvertOldVolToNew(bool hexVolumes) : hexVolumes(hexVolumes) {}  // 0x46BB50

    // Command 0x0C with arg2 == 0 and arg1 != 0: v = arg1 (unless
    // hexVolumes: BCD -> decimal, clamped to 64); arg1 = 2 * v - 1 (uint8
    // wrap), arg2 = 0.
    // With arg2 != 0: arg1 = arg2, arg2 = 0. (symbols.json: processCmd)
    void visitCmd(CmdCell& cmd) override;                               // vtbl +0  0x46BB90

    bool hexVolumes = false;        // +8 song's volume commands were hex (MMD flag), else BCD
};

} // namespace med
