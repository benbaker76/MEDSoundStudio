// ScanSongConvertToMixMode: MMD loader post-conversion of an old 4-channel
// (Amiga) song to mix mode (io.mmd): stereo mix flag, default pans for 8
// tracks, sample-instrument notes moved into the mix-mode range, MIDI
// notes optionally up two octaves.
#pragma once

#include "med/ScanBlock.h"

#include <array>
#include <cstdint>

namespace med {

// 396 bytes, vftable 0xB5E684. The per-instrument tables are indexed by
// the instrument number of the cell (ScanTrack::currentInstr), 0 = no
// instrument: entry 0 is set by run() to "has sample, transpose 0".
class ScanSongConvertToMixMode final : public ScanSong {
public:
    ScanSongConvertToMixMode() = default;                               // 0x46C2E0

    // Notes 1..0x67 of instruments with a sample: MIDI instruments +24 when
    // shiftMidi; others down by octaves while note >= 12 and
    // note + transpose > 36, then +24. (symbols.json: processNote)
    void visitNote(NoteCell& note) override;                            // vtbl +4   0x46BA20
    // flags |= 4 (stereo mix), track pans 0..7 from g_defaultTrackPan8
    // (0xD53D00). symbols.json names this address
    // SubSong::setDefaultTrackVolumes (core.song); it is this override.
    void beginSubSong(SubSong& ss) override;                            // vtbl +20  0x46BA90
    // Fills the tables from the song's 63 instruments, then scan(song).
    void run(Song& song, bool shiftMidi);                               // vtbl +32  0x46C540 (MED: virtual; the class is final)

    // hasSample: Song::samples[i] set and (type != Synth or its data has a
    // length).
    std::array<bool, 64> hasSample{};       // +8
    std::array<int32_t, 64> transpose{};    // +72  Instrument::transpose
    std::array<bool, 64> isMidi{};          // +328 type == Midi
    bool shiftMidi = false;                 // +392
};

} // namespace med
