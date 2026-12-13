// The tracker's edit buffers and block-area operations: MED's 64-byte
// object at g_app+2564 (app().editOps), constructed by 0x442DE0.
// symbols.json names its methods partly EditClipboard::, partly EditOps::;
// it is one class (med/EditClipboard.h is an alias of this one).
//
// It holds the three copy buffers (block, track, range), the last captured
// range rectangle, and the find / replace patterns of the Find & Replace
// dialog. Operations act on the current sub-song's current block
// (PlayPosition::block) at the edit cursor (app().edit), take
// app().songLock where MED took g_app+1576, set app().modified and notify
// the host (MainMsg::SongChanged with lParam 1 where MED sent 0x8101).
//
// The tracker selection (TrackerWin::getSelection 0x4AA510 /
// clearSelection 0x4AC7A0 / invalidateCells 0x4AA430) and the timed status
// text (statusbar_showTimed 0x4B44E0) are UI: see analysis/port/core-ops.md
// for how the port reaches them.
#pragma once

#include "med/Song.h"

#include <cstdint>
#include <memory>

namespace med {

// Flags of Block::copyArea / extractArea / pasteArea (0x442E70..0x4433B0)
// and EditOps::clearArea / copyFlags.
namespace AreaFlags {
constexpr uint32_t AllCmdPages = 0x01;  // every command page (else only app().edit.cmdPage)
constexpr uint32_t ClearSource = 0x02;  // cut: clear the source cells
constexpr uint32_t NoNotes = 0x04;      // leave note cells alone
constexpr uint32_t NoCommands = 0x08;   // leave command cells alone
constexpr uint32_t PerTrack = 0x10;     // pasteArea: one track at a time
}

class EditOps {
public:
    EditOps() = default;                                                // 0x442DE0
    ~EditOps();                                                         // 0x442E20
    EditOps(const EditOps&) = delete;
    EditOps& operator=(const EditOps&) = delete;

    // --- copy buffers -------------------------------------------------------
    // A copy of rangeBuffer (symbols.json says "block buffer at +8": it is
    // the range buffer), or null.
    std::unique_ptr<Block> cloneBuffer() const;                         // 0x443440

    // Current track of the current block -> trackBuffer (all command pages
    // when config 2450 is set); lastCopyKind = 1. cut clears the source.
    void cutTrack();                                                    // 0x444F30
    void copyTrack();                                                   // 0x445020
    // trackBuffer -> current block at the cursor track, line 0.
    void pasteTrack();                                                  // 0x4450E0

    // Whole current block -> blockBuffer.
    void cutBlock();                                                    // 0x445150
    void copyBlock();                                                   // 0x445230
    // Under the song lock: resize the current block to blockBuffer's
    // lines / tracks / command pages, then paste it at 0,0.
    void pasteBlock();                                                  // 0x4452E0

    // --- range --------------------------------------------------------------
    // Marked range (tracker selection, app().edit.rangeMarked) or else the
    // cursor cell -> rangeTrack0..rangeLine1, rangeBlock, rangeModeSrc,
    // copyFlags (mode 3 -> 0, mode 1 -> NoCommands, mode 2 -> NoNotes;
    // | AllCmdPages when config 2450 is set).
    void captureRange();                                                // 0x445400
    // Marked range -> rangeBuffer (cut: | ClearSource), lastCopyKind = 0,
    // rangeMode = rangeModeSrc; clears the selection. No range: status
    // text 290.
    void copyRangeImpl(bool cut);                                       // 0x445560
    void cutRange() { copyRangeImpl(true); }                            // 0x445650
    void copyRange() { copyRangeImpl(false); }                          // 0x445660
    // A new Block holding the marked range, or null without a range.
    std::unique_ptr<Block> extractRange();                              // 0x445670
    // rangeBuffer set and lastCopyKind != 1: pasteRangeBuffer(); else
    // pasteTrack().
    void pasteRange();                                                  // 0x4457D0
    // rangeBuffer -> current block at the cursor (or at a marked one-cell
    // range in mode 3); flags from rangeMode: 3 -> AllCmdPages, 1 ->
    // AllCmdPages|NoCommands, else AllCmdPages|NoNotes. No buffer: status
    // text 291. (0x4456C0 is not in symbols.json: Hex-Rays merged it into
    // 0x4457D0's JUMPOUT.)
    void pasteRangeBuffer();                                            // 0x4456C0
    // Edit > Erase range: captureRange, clearArea over it, clear the
    // selection, SongChanged. No range: status text 290.
    void rangeOperation();                                              // 0x4457F0
    // Clears the cells of a rectangle (flags as AreaFlags; NoNotes /
    // NoCommands / AllCmdPages, cmd page app().edit.cmdPage otherwise).
    // Armadillo nanomites: its conditional jumps are int3 in MED.exe
    // (symbols.json: unk_noreturn_443190, util); see the notes.
    void clearArea(Block& b, int32_t line, int32_t track, int32_t lines, int32_t tracks,
                   uint32_t flags);                                     // 0x443190
    // From the cursor line to the end of the block: the cursor track, or
    // every track when allTracks.
    void eraseFromCursor(bool allTracks);                               // 0x446170
    // Rotates each range line's cells across the range's tracks by an
    // amount growing with the line (wrapping at the range width).
    void rotateRangeTracks();                                           // 0x4462B0
    // Every range cell of command page app().edit.cmdPage =
    // {cmd >> 16, cmd >> 8, cmd} (low 24 bits).
    void fillRangeCommand(uint32_t cmd);                                // 0x446610

    // --- generated slides (GenSlideDlg, menu) ------------------------------
    // Over the captured range: command g_cmdTable[cmdIndex] with its
    // argument interpolated from startVal to endVal in 16.16 fixed point
    // per line, laid out per the table entry's argument format (+7 & 0xF).
    void generateCmdSlide(int32_t cmdIndex, uint32_t startVal, uint32_t endVal);  // 0x44E020
    // From the previous note in the cursor track to the next one: Amiga
    // period difference (3579545 / Mixer::getNoteFrequency) spread over the
    // lines from the cursor line as commands 1/2 (pitchSlide: source note
    // at or above the cursor, commands up to the line before the next note)
    // or 3 (tone portamento: source note above the cursor, commands up to
    // the target note's line; the target note moves to the first line that
    // gets a command). __stdcall in MED.exe: it does not use the object.
    static void makePortamentoSlide(bool pitchSlide);                   // 0x44E640

    // --- data ---------------------------------------------------------------
    std::unique_ptr<Block> blockBuffer;  // +0
    std::unique_ptr<Block> trackBuffer;  // +4
    std::unique_ptr<Block> rangeBuffer;  // +8
    int32_t rangeMode = 0;               // +12 range mode (1 notes, 2 commands, 3 both) rangeBuffer was copied with
    int32_t lastCopyKind = 0;            // +16 1: the last copy was a track (pasteRange pastes trackBuffer)
    int32_t rangeTrack0 = 0;             // +20 captured range, inclusive
    int32_t rangeTrack1 = 0;             // +24
    int32_t rangeLine0 = 0;              // +28
    int32_t rangeLine1 = 0;              // +32
    Block* rangeBlock = nullptr;         // +36 block the range was captured in (not owned)
    int32_t rangeModeSrc = 0;            // +40 app().edit.rangeMode at capture
    uint32_t copyFlags = 0;              // +44 AreaFlags for the captured range
    NoteCell findNote;                   // +48 Find & Replace patterns (edit_grabFindPattern ...)
    NoteCell replaceNote;                // +50
    CmdCell findCmd;                     // +52
    CmdCell replaceCmd;                  // +56
    uint16_t findMask = 0;               // +60 FindMask bits (med/ScanRangeOp.h)
    uint16_t replaceMask = 0;            // +62
};

} // namespace med
