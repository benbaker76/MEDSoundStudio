// MED's pattern visitors ("Scan*", RTTI names from MED.exe). A visitor walks
// note cells and command cells of a block rectangle and calls three hooks:
// visitCmd for every command page's cell, visitNote for the note cell,
// visitCell for the pair (once per command page). currentInstr follows the
// last non-zero instrument seen on the track being walked (reset to 0 at
// the top of each track), so a visitor can filter on it.
//
// Hierarchy (RTTI class hierarchy descriptors):
//   ScanTrack                        vftable 0xB5C258  slots 0..3
//     ScanBlock                      vftable 0xB5C338  + slot 4
//       ScanSubSong                  vftable 0xB5C350  + slots 5, 6
//         ScanSong                   vftable 0xB5C370  + slot 7
//           ScanInstrsUsed, ScanMapInstruments, ScanRangeOp (...),
//           ScanSongConvertToMixMode, ScanSongConvertTempo
//       ScanConvertOldVolToNew, ScanUsesExtCmds  (ScanBlock children)
//
// MED's visitors have no virtual destructor (none is in any vftable) and
// live on the stack; the port keeps that: the destructor is protected and
// non-virtual so a visitor is never deleted through a base pointer.
#pragma once

#include <cstdint>

namespace med {

class Block;
class SubSong;
class Song;
struct NoteCell;
struct CmdCell;

// ScanTrack, 8 bytes. Root of the hierarchy.
class ScanTrack {
public:
    // 0x433980 (ScanTrack ctor; never called in MED.exe: ScanTrack is only
    // used as a base)
    ScanTrack() = default;

    // Hooks; MED's defaults are the empty `ret 4` / `ret 8` stubs.
    virtual void visitCmd(CmdCell& /*cmd*/) {}                          // vtbl +0   default 0x433990
    virtual void visitNote(NoteCell& /*note*/) {}                       // vtbl +4   default 0x4339A0
    virtual void visitCell(NoteCell& /*note*/, CmdCell& /*cmd*/) {}     // vtbl +8   default 0x4339B0
    // Whole track: scanRange(b, track, 0, track, numLines - 1).
    virtual void scanTrack(Block& b, int32_t track);                    // vtbl +12  0x433930

    // Tracks trk0..trk1, lines line0..line1 (inclusive, clipped to the
    // block). For every cell: visitNote, then per command page visitCmd and
    // visitCell.
    void scanRange(Block& b, int32_t trk0, int32_t line0, int32_t trk1, int32_t line1);  // 0x433840

    int32_t currentInstr = 0;   // +4 last non-zero instrument number on the track (1-based)

protected:
    ~ScanTrack() = default;
    ScanTrack(const ScanTrack&) = default;
    ScanTrack& operator=(const ScanTrack&) = default;
};

// ScanBlock, 8 bytes: adds the whole-block walk.
class ScanBlock : public ScanTrack {
public:
    ScanBlock() = default;                                              // 0x4369E0

    // Every track of the block.
    virtual void scanBlock(Block& b);                                   // vtbl +16  0x433950

protected:
    ~ScanBlock() = default;
    ScanBlock(const ScanBlock&) = default;
    ScanBlock& operator=(const ScanBlock&) = default;
};

// ScanSubSong, 8 bytes: every block of a sub-song.
class ScanSubSong : public ScanBlock {
public:
    ScanSubSong() = default;                                            // 0x4384C0

    // Called once before the sub-song's blocks are walked (default: the
    // empty stub 0x4384D0).
    virtual void beginSubSong(SubSong& /*ss*/) {}                       // vtbl +20  default 0x4384D0
    // beginSubSong, then scanRange over every track of every block.
    // (ScanSong's vftable has 0x43F140 here, a `jmp` to this function.)
    virtual void scan(SubSong& ss);                                     // vtbl +24  0x43F0C0

protected:
    ~ScanSubSong() = default;
    ScanSubSong(const ScanSubSong&) = default;
    ScanSubSong& operator=(const ScanSubSong&) = default;
};

// ScanSong, 8 bytes: every sub-song of a song.
class ScanSong : public ScanSubSong {
public:
    ScanSong() = default;                                               // 0x4397A0

    using ScanSubSong::scan;
    // scan(SubSong&) over song.subSongs in order.
    virtual void scan(Song& song);                                      // vtbl +28  0x43F150

protected:
    ~ScanSong() = default;
    ScanSong(const ScanSong&) = default;
    ScanSong& operator=(const ScanSong&) = default;
};

} // namespace med
