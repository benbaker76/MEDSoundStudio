// Range operations as visitors: transpose and find / replace.
#include "med/ScanRangeOp.h"

#include "med/AppState.h"
#include "med/Song.h"

namespace med {

// 0x443470
void ScanRangeTranspose::visitNote(NoteCell& note)
{
    if (instrumentFilter && currentInstr != instrumentFilter)
        return;
    const uint8_t n = note.note;
    if (!n || n > 0x7F)
        return;
    int32_t v = n + semitones;
    if (v <= 0 || v > 127) {
        if (outOfRangeMode == Keep) {
            note.note = n;
            app().modified = true;
            return;
        }
        if (outOfRangeMode == Clear) {
            note.instr = 0;
            note.note = 0;
            app().modified = true;
            return;
        }
        if (outOfRangeMode == WrapOctave) {
            // MED's arithmetic: unsigned divisions, and above 127 only the
            // low byte of the downward correction is added.
            if (v <= 0)
                v += int32_t(12u * (uint32_t(-v) / 12u) + 12u);
            if (v > 127)
                v = uint8_t(v + uint8_t(-12 - int32_t(12u * (uint32_t(v - 128) / 12u))));
        }
        // Any other mode value stores the out-of-range note truncated.
    }
    note.note = uint8_t(v);
    app().modified = true;
}

// 0x443540 (__usercall: findCmd@eax, mask@dx, cmd@ecx, findNote@esi, note on the stack)
bool noteCellMatches(const CmdCell& findCmd, uint16_t mask, const CmdCell& cmd, const NoteCell& findNote,
                     const NoteCell& note)
{
    return ((mask & FindMask::Note) || note.note == findNote.note)
        && ((mask & FindMask::InstrHi) || ((findNote.instr ^ note.instr) & 0xF0) == 0)
        && ((mask & FindMask::InstrLo) || ((findNote.instr ^ note.instr) & 0x0F) == 0)
        && ((mask & FindMask::CmdHi) || ((findCmd.cmd ^ cmd.cmd) & 0xF0) == 0)
        && ((mask & FindMask::CmdLo) || ((findCmd.cmd ^ cmd.cmd) & 0x0F) == 0)
        && ((mask & FindMask::Arg1Hi) || ((findCmd.arg1 ^ cmd.arg1) & 0xF0) == 0)
        && ((mask & FindMask::Arg1Lo) || ((findCmd.arg1 ^ cmd.arg1) & 0x0F) == 0)
        && ((mask & FindMask::Arg2Hi) || ((findCmd.arg2 ^ cmd.arg2) & 0xF0) == 0)
        && ((mask & FindMask::Arg2Lo) || ((findCmd.arg2 ^ cmd.arg2) & 0x0F) == 0);
}

// 0x4435E0
// Each "hi" expression keeps the destination's low nibble and takes the
// source's high nibble; each "lo" expression the other way round.
void noteCellApplyReplace(const NoteCell& srcNote, const CmdCell& srcCmd, NoteCell& dstNote, CmdCell& dstCmd,
                          uint16_t mask)
{
    if (!(mask & FindMask::Note))
        dstNote.note = srcNote.note;
    if (!(mask & FindMask::InstrHi))
        dstNote.instr = uint8_t(srcNote.instr ^ ((dstNote.instr ^ srcNote.instr) & 0xF));
    if (!(mask & FindMask::InstrLo))
        dstNote.instr ^= uint8_t((dstNote.instr ^ srcNote.instr) & 0xF);
    if (!(mask & FindMask::CmdHi))
        dstCmd.cmd = uint8_t(srcCmd.cmd ^ ((dstCmd.cmd ^ srcCmd.cmd) & 0xF));
    if (!(mask & FindMask::CmdLo))
        dstCmd.cmd ^= uint8_t((dstCmd.cmd ^ srcCmd.cmd) & 0xF);
    if (!(mask & FindMask::Arg1Hi))
        dstCmd.arg1 = uint8_t(srcCmd.arg1 ^ ((dstCmd.arg1 ^ srcCmd.arg1) & 0xF));
    if (!(mask & FindMask::Arg1Lo))
        dstCmd.arg1 ^= uint8_t((dstCmd.arg1 ^ srcCmd.arg1) & 0xF);
    if (!(mask & FindMask::Arg2Hi))
        dstCmd.arg2 = uint8_t(srcCmd.arg2 ^ ((dstCmd.arg2 ^ srcCmd.arg2) & 0xF));
    if (!(mask & FindMask::Arg2Lo))
        dstCmd.arg2 ^= uint8_t((dstCmd.arg2 ^ srcCmd.arg2) & 0xF);
}

// 0x443690
void ScanRangeReplaceNote::visitCell(NoteCell& note, CmdCell& cmd)
{
    if (noteCellMatches(*findCmd, findMask, cmd, *findNote, note)) {
        noteCellApplyReplace(*replNote, *replCmd, note, cmd, replMask);
        app().modified = true;
    }
}

} // namespace med
