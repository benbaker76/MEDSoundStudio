// The tracker's range operations as visitors (Edit > Transpose, octave /
// halfstep up/down, Find & Replace): ScanRangeOp and its children. They run
// through edit_runScanOp (med/BlockEdit.h) over the marked range, the
// current track / block, the sub-song or the whole song.
//
// Also the find / replace cell matcher (noteCellMatches, noteCellApplyReplace)
// that edit_findNext / edit_findPrevious use directly.
#pragma once

#include "med/ScanBlock.h"

#include <cstdint>

namespace med {

struct NoteCell;
struct CmdCell;

// Find / replace masks (EditOps::findMask / replaceMask, the masks given
// to ScanRangeReplaceNote): a set bit means "ignore this field".
namespace FindMask {
constexpr uint16_t Arg2Lo = 0x001;
constexpr uint16_t Arg2Hi = 0x002;
constexpr uint16_t Arg1Lo = 0x004;
constexpr uint16_t Arg1Hi = 0x008;
constexpr uint16_t CmdLo = 0x010;
constexpr uint16_t CmdHi = 0x020;
constexpr uint16_t InstrLo = 0x040;
constexpr uint16_t InstrHi = 0x080;
constexpr uint16_t Note = 0x100;
}

// True when the cell (note, cmd) matches the pattern (findNote, findCmd) in
// every field whose mask bit is clear (MED's argument order kept).
// 0x443540 (__usercall: findCmd@eax, mask@dx, cmd@ecx, findNote@esi, note on the stack)
bool noteCellMatches(const CmdCell& findCmd, uint16_t mask, const CmdCell& cmd,
                     const NoteCell& findNote, const NoteCell& note);

// Writes the replacement's fields whose mask bit is clear into (dstNote,
// dstCmd). For the high-nibble fields MED's expression keeps the low nibble
// of the destination and takes the high nibble from the source; port it as
// written.
// 0x4435E0
void noteCellApplyReplace(const NoteCell& srcNote, const CmdCell& srcCmd, NoteCell& dstNote,
                          CmdCell& dstCmd, uint16_t mask);

// ScanRangeOp, 12 bytes (vftable 0xB5C5B0, same slots as ScanSong).
class ScanRangeOp : public ScanSong {
public:
    ScanRangeOp() = default;                                            // 0x444E30

    // 0 = every instrument; else only cells whose currentInstr equals it
    // (edit_runScanOp sets curInstrument + 1 when the scope value has
    // bit 31 set).
    int32_t instrumentFilter = 0;   // +8

protected:
    ~ScanRangeOp() = default;
    ScanRangeOp(const ScanRangeOp&) = default;
    ScanRangeOp& operator=(const ScanRangeOp&) = default;
};

// ScanRangeTranspose, 20 bytes (vftable 0xB5C5F8).
class ScanRangeTranspose : public ScanRangeOp {
public:
    // How a transposed note outside 1..127 is handled (config 2400).
    enum OutOfRange : int32_t { WrapOctave = 0, Keep = 1, Clear = 2 };

    explicit ScanRangeTranspose(int32_t semitones) : semitones(semitones) {}  // 0x444E80

    // Notes 1..127 (filtered by instrumentFilter) += semitones; sets
    // app().modified.
    void visitNote(NoteCell& note) override;                            // vtbl +4  0x443470

    int32_t semitones = 0;          // +12
    int32_t outOfRangeMode = 0;     // +16 OutOfRange; edit_octaveUp etc. set it from config 2400
};

class ScanRangeOctaveDown final : public ScanRangeTranspose {
public:
    ScanRangeOctaveDown() : ScanRangeTranspose(-12) {}                  // 0x444EA0 (vftable 0xB5C61C)
};

class ScanRangeOctaveUp final : public ScanRangeTranspose {
public:
    ScanRangeOctaveUp() : ScanRangeTranspose(12) {}                     // 0x444EB0 (vftable 0xB5C640)
};

class ScanRangeHalfstepDown final : public ScanRangeTranspose {
public:
    ScanRangeHalfstepDown() : ScanRangeTranspose(-1) {}                 // 0x444EC0 (vftable 0xB5C664)
};

class ScanRangeHalfstepUp final : public ScanRangeTranspose {
public:
    ScanRangeHalfstepUp() : ScanRangeTranspose(1) {}                    // 0x444ED0 (vftable 0xB5C688)
};

// ScanRangeReplaceNote, 32 bytes (vftable 0xB5C5D4). Points at the
// patterns kept in EditOps (+48..+62); does not own them.
class ScanRangeReplaceNote final : public ScanRangeOp {
public:
    // 0x444E40
    ScanRangeReplaceNote(const NoteCell* findNote, const CmdCell* findCmd, const NoteCell* replNote,
                         const CmdCell* replCmd, uint16_t findMask, uint16_t replMask)
        : findNote(findNote), replNote(replNote), findCmd(findCmd), replCmd(replCmd),
          findMask(findMask), replMask(replMask) {}

    // noteCellMatches -> noteCellApplyReplace, sets app().modified. MED does
    // not check instrumentFilter here.
    void visitCell(NoteCell& note, CmdCell& cmd) override;              // vtbl +8  0x443690

    const NoteCell* findNote = nullptr;   // +12
    const NoteCell* replNote = nullptr;   // +16
    const CmdCell* findCmd = nullptr;     // +20
    const CmdCell* replCmd = nullptr;     // +24
    uint16_t findMask = 0;                // +28 FindMask bits
    uint16_t replMask = 0;                // +30 FindMask bits
};

} // namespace med
