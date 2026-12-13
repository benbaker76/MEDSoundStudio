// Standard MIDI File import (0x4A21B0..0x4A2540), settings 2900..2913
// (SMF load dialog). While importing, empty note cells are marked 0x81
// (Block::markAllEmpty 0x4A1F00) so that "free" can be told from "held";
// the marks are cleared to 0 at the end. MED kept the import state in
// globals; they stay static here for the port-first pass.
#pragma once

#include <cstdint>

namespace med {

class MFile;
class Song;
class SubSong;

class SmfLoader {
public:
    // 0x4A2540: reads settings 2900..2913 (lines per block, ticks per line,
    // command pages, first-track advance), MThd (format <= 1, <= 128
    // tracks), the MTrk chunks, converts note on/off (lengths through
    // SmfReader::findNoteOff), tempo meta, CC1 -> 0x04, CC7 -> 0x17,
    // CC10 -> 0x0E, other CCs, program change, aftertouch, pitch bend.
    static void load(Song& song, MFile& f);

    // 0x4A21B0: resizes block `blockIdx` to importLines x importTracks if it
    // differs, and appends new blocks (all cells 0x81) until it exists.
    static void ensureBlock(unsigned blockIdx, SubSong& ss);

    // 0x4A22D0: true when `numLines` cells from (block, line) down `track`
    // are all 0x81, continuing into following blocks (ensureBlock'd).
    static bool isTrackFree(int line, SubSong& ss, unsigned block, int track, int numLines);

    // 0x4A2340: numLines cells down `track` from (block, line), across block
    // boundaries: the first gets {note, instr}, the others {0, instr}
    // (hold). Raises maxTrack. Always returns false (MED: 0).
    static bool placeNote(int line, SubSong& ss, uint8_t note, uint8_t instr, unsigned block, int track, int numLines);

    // 0x4A23C0: command into page `page` (pages added with
    // Block::setNumCmdPages as needed; page 0 = no command, nothing
    // written; the cell used is cmdPages[page - 1]). track <= 64: that
    // track (ignored if >= numTracks). Larger values are a negated MIDI
    // channel (unsigned -1..-16): the first track from firstTrack whose cell
    // is empty or holds the same command gets it, with the channel stored
    // in that note cell's instrument byte. Port the loop as decompiled.
    static void placeCommand(unsigned block, SubSong& ss, int page, int line, unsigned track,
                             uint8_t cmd, uint8_t arg1, uint8_t arg2);

    // 0x4A24A0: first free track from firstTrack for `len` lines (min 1),
    // places note + 1 with instrument (channel + 1), and a 0x0C velocity
    // command on velPage if vel != 127. Returns false (MED: placeNote's 0,
    // or 0 when no track is free).
    static bool addNote(int len, unsigned block, SubSong& ss, uint8_t status, uint8_t note, uint8_t vel, int line);

    // MED's import globals.
    static inline int32_t importTracks = 0;          // 0xDC8898 setting 2901, 1..64
    static inline int32_t modWheelPage = 0;          // 0xDC88A4 setting 2904
    static inline int32_t tempoPage = 0;             // 0xDC88A8 setting 2903
    static inline int32_t programPage = 0;           // 0xDC889C setting 2906
    static inline int32_t importTick = 0;            // 0xDC88A0 absolute tick in the track
    static inline int32_t volumePage = 0;            // 0xDC88AC setting 2907
    static inline const uint8_t* trackBuffers[128] = {};  // 0xDC88B0 MTrk data
    static inline int32_t firstTrack = 0;            // 0xDC8AB0 (advances per MIDI track with setting 2912)
    static inline int32_t otherCcPage = 0;           // 0xDC8AB4 setting 2913
    static inline int32_t maxTrack = 0;              // 0xDC8AB8 highest track used
    static inline int32_t importLines = 0;           // 0xDC8ABC setting 2910
    static inline int32_t aftertouchPage = 0;        // 0xDC8AC0 setting 2908
    static inline int32_t velPage = 0;               // 0xDC8AC4 setting 2902
    static inline int32_t pitchBendPage = 0;         // 0xDC8AC8 setting 2909
    static inline int32_t importLinesPerBeat = 0;    // 0xDC8ACC setting 2911
    static inline int32_t panPage = 0;               // 0xDC8AD0 setting 2905
};

} // namespace med
