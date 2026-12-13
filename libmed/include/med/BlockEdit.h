// The tracker's block edit commands (Block menu, Edit > Insert/Delete,
// transpose, find / replace) and the cell writers the tracker's key input
// uses. Free functions in MED.exe (names from symbols.json); they act on
// the current song's current sub-song's current block at the edit cursor
// (app().edit), set app().modified and notify the host.
//
// Where MED read a scope from the RangeOpArea control of a dialog / status
// bar (SendMessage(ctrl, 0x502, 0, &value)), the port takes that value as
// an argument: the low byte is the scope (0 song, 1 sub-song, 2 block,
// 3 track), bit 31 restricts the operation to the current instrument. A
// marked range (app().edit.rangeMarked, mode != 2) overrides the scope.
#pragma once

#include <cstdint>

namespace med {

class ScanRangeOp;

// RangeOpArea control ids MED read the scope from.
constexpr int RangeOpTransposeCtrl = 0x537;  // transpose / octave / halfstep
constexpr int RangeOpReplaceCtrl = 0x54F;    // find & replace

// --- block structure (under app().songLock) --------------------------------
// New block with the lines from the cursor down, inserted after the
// current one; the current one keeps the lines above the cursor.
void edit_splitBlock();                                                  // 0x4458A0
// Next block's lines appended (max 9999, else text 293), next block
// deleted; text 292 on the last block.
void edit_joinWithNextBlock();                                           // 0x445A60
// One line more (max 9999), lines from the cursor down move down.
void edit_insertLine();                                                  // 0x445C40
// Lines below the cursor move up, one line less (min 1).
void edit_deleteLine();                                                  // 0x445D70
// A track column at the cursor track, in the current block or in all
// blocks (max 64 / min 1 tracks).
void edit_insertDeleteTrack(bool allBlocks, bool insert);                // 0x445EC0
// The cursor track's lines from the cursor down move up (del) or down
// (insert; the last line is lost), all command pages.
void edit_insertDeleteLineInTrack(bool del);                             // 0x446040
// Block length * factor (max 9999, else text 641), lines spread apart.
void edit_expandBlock(uint32_t factor);                                  // 0x4466E0
// Every factor-th line kept, length / factor (text 642 not divisible,
// 643 fewer than 2 lines).
void edit_shrinkBlock(uint32_t factor);                                  // 0x4467D0

// --- range operations through visitors (med/ScanRangeOp.h) ------------------
// Runs op over the marked range, or by scope: 0 op.scan(song),
// 1 op.scan(curSubSong), 2 op.scanBlock(current block), 3 op.scanTrack
// (current block, cursor track). Sets op.instrumentFilter from bit 31.
// MED: edit_runScanOp(ScanBlock* op, int scopeCtrlId).
void edit_runScanOp(ScanRangeOp& op, int32_t scope);                     // 0x446920
// ScanRangeOctaveUp etc. with outOfRangeMode = config 2400, scope of
// control RangeOpTransposeCtrl.
void edit_octaveUp(int32_t scope);                                       // 0x447010
void edit_octaveDown(int32_t scope);                                     // 0x447060
void edit_halfstepUp(int32_t scope);                                     // 0x4470B0
void edit_halfstepDown(int32_t scope);                                   // 0x447100
// ScanRangeReplaceNote with app().editOps's patterns and masks, scope of
// control RangeOpReplaceCtrl.
void edit_replaceAll(int32_t scope);                                     // 0x4473A0

// --- find ------------------------------------------------------------------
// From the cursor, backwards / forwards through lines, tracks and blocks
// of the current sub-song (all command pages) for a cell matching the find
// pattern; moves the edit position, cursor track and command page there.
// Text 393 and false when nothing is found.
bool edit_findPrevious();                                                // 0x446B20
bool edit_findNext();                                                    // 0x446D90
// The cell under the cursor (note, command of the current page) -> the
// find / replace pattern, mask 0; refreshes control 1353 / 1352.
void edit_grabFindPattern();                                             // 0x447160
void edit_grabReplacePattern();                                          // 0x447270

// --- cell writers (tracker key input) ---------------------------------------
// Note and instrument at (line, track) of the current block; volume != 127
// also writes command 0x0C volume on command page 0.
void editor_setNoteAt(uint8_t note, int32_t line, int32_t track, uint8_t instr, int32_t volume);  // 0x4AE040
// {packedCmd >> 16, packedCmd >> 8, packedCmd} on command page `page`.
// MED passed packedCmd in ebx.
void editor_setCmdAt(uint32_t packedCmd, int32_t line, int32_t track, int32_t page);  // 0x4AE150
// One hex digit: column 1/2 instrument high/low (note cell), 3/4 command,
// 5/6 arg1, 7/8 arg2 high/low (command page `page`).
void editor_setNibbleAt(uint8_t value, int32_t line, int32_t track, int32_t page, int32_t column);  // 0x4AE1F0

} // namespace med
