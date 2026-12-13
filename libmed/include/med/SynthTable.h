// The two 128-byte programs of a synth sound (SynthSound::volTable +40 and
// ::wfTable +168): bytes < 0x80 are values, 0xF0..0xFF commands. The synth
// player is Player::runSynthSequences (0x48A590, declared in med/Player.h,
// implemented by core.synth in src/Core/SynthPlayer.cpp); the synth editor
// inserts and deletes table lines through SynthTable.
#pragma once

#include "med/SynthSound.h"

#include <array>
#include <cstdint>

namespace med {

// Volume table commands (as Player::runSynthSequences reads them).
enum SynthVolCmd : uint8_t {
    SynthVolSpd = 0xF0,   // arg: volume speed (ticks per step)
    SynthVolWai = 0xF1,   // arg: wait
    SynthVolChd = 0xF2,   // arg: slide down
    SynthVolChu = 0xF3,   // arg: slide up
    SynthVolEn1 = 0xF4,   // arg: envelope wave (played once)
    SynthVolEn2 = 0xF5,   // arg: envelope wave (looped)
    SynthVolEst = 0xF6,   // end envelope
    SynthVolJws = 0xFA,   // arg: jump the waveform table to position
    SynthVolHlt = 0xFB,   // halt
    SynthVolJmp = 0xFE,   // arg: jump to position
    SynthVolEnd = 0xFF,   // end (halt)
};

// Waveform table commands.
enum SynthWfCmd : uint8_t {
    SynthWfSpd = 0xF0,    // arg: waveform speed
    SynthWfWai = 0xF1,    // arg: wait
    SynthWfChd = 0xF2,    // arg: pitch slide down (period up)
    SynthWfChu = 0xF3,    // arg: pitch slide up
    SynthWfVbd = 0xF4,    // arg: vibrato depth
    SynthWfVbs = 0xF5,    // arg: vibrato speed
    SynthWfRes = 0xF6,    // reset pitch
    SynthWfVwf = 0xF7,    // arg: vibrato waveform (0 sine, n = wave n-1)
    SynthWfJvs = 0xFA,    // arg: jump the volume table to position
    SynthWfHlt = 0xFB,    // halt
    SynthWfArp = 0xFC,    // arpeggio: the following values (< 0x80) are note offsets
    SynthWfJmp = 0xFE,    // arg: jump to position
    SynthWfEnd = 0xFF,    // end (halt)
};

using SynthTableBytes = std::array<uint8_t, SynthSound::TableLength>;

class SynthTable {
public:
    // 0x4A48F0 (synthTableInsert): shift table[pos..126] up one, table[pos]
    // = 0; then for every 0xFE (JMP) among the first len bytes whose target
    // is >= pos and < 0x7F, target + 1. pos <= 127. MED: table in edx, pos
    // in edi, len on the stack.
    static void insertAt(SynthTableBytes& table, int pos, int len);

    // 0x4A4A00 (synthTableDelete): shift table[pos+1..127] down one,
    // table[127] = 0xFF; then every JMP among the first len bytes whose
    // target is >= pos, < 0x7F and nonzero gets target - 1.
    static void deleteAt(SynthTableBytes& table, int pos, int len);
};

// 0xB5EEF0: the synth vibrato's default waveform (F7 00): one sine period
// in 32 int16 steps, 0, 6393, 12539 ... 32767 ... (read by
// Player::runSynthSequences as [(phase >> 4) & 31]). Defined in
// src/Core/SynthTable.cpp with MED's values.
extern const std::array<int16_t, 32> g_synthVibratoWave;

} // namespace med
