// ScanSongConvertTempo: MMD loader post-conversion of old (pre-BPM) tempos
// (io.mmd). Per sub-song: BPM mode, 4 lines per beat, tempo through the old
// tempo table; per cell: command 0x0F arguments 1..10 through the same
// table, 11..240 -> 99.
#pragma once

#include "med/ScanBlock.h"

#include <cstdint>

namespace med {

// MED's old tempo table, byte_B5E5BF, indexed by the old tempo 1..10:
// {64, 179, 164, 152, 141, 131, 123, 116, 110, 104, 0}. Entry 10 is 0 in
// MED.exe (the next byte after the table); kept as it is.
extern const uint8_t g_oldTempoTable[11];

// 8 bytes, vftable 0xB5E6AC.
class ScanSongConvertTempo final : public ScanSong {
public:
    ScanSongConvertTempo() = default;                                   // 0x46C2F0

    // symbols.json: ScanSongConvertTempo::processCmd
    void visitCmd(CmdCell& cmd) override;                               // vtbl +0   0x46B9E0
    // bpmMode = 1, linesPerBeat = 4, tempo >= 10 -> 99 else
    // g_oldTempoTable[tempo]. symbols.json names this address
    // Instrument::convertOldDefaults (core.song); it is this override.
    void beginSubSong(SubSong& ss) override;                            // vtbl +20  0x46BBE0
};

} // namespace med
