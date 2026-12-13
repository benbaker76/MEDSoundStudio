// EditOps (symbols.json: EditClipboard / EditOps): the tracker's copy
// buffers and block-area edit operations, MED's object at g_app+2564.
#include "med/EditOps.h"

#include "EditHelpers.h"
#include "med/CmdTable.h"
#include "med/Config.h"
#include "med/Mixer.h"
#include "med/Player.h"

#include <mutex>

namespace med {

using namespace ops;

namespace {

// The current block, read under the position lock as MED did inline.
Block* lockedCurrentBlock(SubSong& ss)
{
    uint32_t idx;
    {
        std::lock_guard<std::recursive_mutex> g(ss.position.lock);
        idx = uint32_t(ss.position.block);
    }
    return blockAt(ss, idx);
}

int32_t lockedCurrentLine(SubSong& ss)
{
    std::lock_guard<std::recursive_mutex> g(ss.position.lock);
    return ss.position.line;
}

bool allCmdPagesSetting()
{
    return Config::getValue(cfg::EditAffectAllCommandPages) != 0;
}

} // namespace

// 0x442E20: the three buffers.
EditOps::~EditOps() = default;

// 0x443440
std::unique_ptr<Block> EditOps::cloneBuffer() const
{
    if (rangeBuffer)
        return Block::extractArea(rangeBuffer.get(), 0, rangeBuffer->numLines, 0, rangeBuffer->numTracks, 0);
    return nullptr;
}

// 0x444F30
void EditOps::cutTrack()
{
    AppState& a = app();
    if (!a.curSong)
        return;
    trackBuffer.reset();
    lastCopyKind = 1;
    Block* b = lockedCurrentBlock(*curSubSong());
    trackBuffer = Block::extractArea(b, 0, b->numLines, a.edit.track, 1,
                                     (allCmdPagesSetting() ? 1u : 0u) + AreaFlags::ClearSource);
    a.modified = true;
    songChanged(1);
}

// 0x445020
void EditOps::copyTrack()
{
    AppState& a = app();
    if (!a.curSong)
        return;
    trackBuffer.reset();
    lastCopyKind = 1;
    Block* b = lockedCurrentBlock(*curSubSong());
    trackBuffer = Block::extractArea(b, 0, b->numLines, a.edit.track, 1, allCmdPagesSetting() ? 1u : 0u);
}

// 0x4450E0
void EditOps::pasteTrack()
{
    AppState& a = app();
    if (!trackBuffer || !a.curSong)
        return;
    const int32_t track = a.edit.track;
    Block::pasteArea(trackBuffer.get(), curSubSong()->getCurrentBlock(), 0, track, AreaFlags::AllCmdPages);
    a.modified = true;
    songChanged(1);
}

// 0x445150
void EditOps::cutBlock()
{
    AppState& a = app();
    if (!a.curSong)
        return;
    blockBuffer.reset();
    Block* b = lockedCurrentBlock(*curSubSong());
    blockBuffer = Block::extractArea(b, 0, b->numLines, 0, b->numTracks,
                                     (allCmdPagesSetting() ? 1u : 0u) + AreaFlags::ClearSource);
    a.modified = true;
    songChanged(0);
}

// 0x445230
void EditOps::copyBlock()
{
    AppState& a = app();
    if (!a.curSong)
        return;
    blockBuffer.reset();
    Block* b = lockedCurrentBlock(*curSubSong());
    blockBuffer = Block::extractArea(b, 0, b->numLines, 0, b->numTracks, allCmdPagesSetting() ? 1u : 0u);
}

// 0x4452E0
void EditOps::pasteBlock()
{
    AppState& a = app();
    if (!blockBuffer || !a.curSong)
        return;
    {
        std::lock_guard<std::recursive_mutex> g(a.songLock);
        curSubSong()->getCurrentBlock()->resize(blockBuffer->numLines, blockBuffer->numTracks);
        curSubSong()->getCurrentBlock()->setNumCmdPages(blockBuffer->numCmdPages);
        Block::pasteArea(blockBuffer.get(), curSubSong()->getCurrentBlock(), 0, 0, AreaFlags::AllCmdPages);
    }
    a.modified = true;
    songChanged(0);
}

// 0x445400
// Without a marked range the cursor cell is the range; rangeModeSrc and
// copyFlags then keep their previous values (only the all-pages bit is
// or-ed in), as in MED.
void EditOps::captureRange()
{
    AppState& a = app();
    if (a.edit.rangeMarked) {
        rangeBlock = trackerSelection(rangeTrack0, rangeLine0, rangeTrack1, rangeLine1);
        rangeModeSrc = a.edit.rangeMode;
        if (rangeModeSrc == 3)
            copyFlags = 0;
        else
            copyFlags = 4u * (rangeModeSrc == 1) + 4u;   // notes only: NoCommands; commands only: NoNotes
    } else {
        SubSong& ss = *curSubSong();
        rangeBlock = lockedCurrentBlock(ss);
        const int32_t line = lockedCurrentLine(ss);
        rangeLine1 = line;
        rangeLine0 = line;
        rangeTrack1 = a.edit.track;
        rangeTrack0 = a.edit.track;
    }
    if (allCmdPagesSetting())
        copyFlags |= AreaFlags::AllCmdPages;
}

// 0x445560
// A cut leaves ClearSource set in copyFlags afterwards (MED did too).
void EditOps::copyRangeImpl(bool cut)
{
    AppState& a = app();
    if (!a.curSong || !a.edit.rangeMarked) {
        statusText(290);
        return;
    }
    captureRange();
    rangeBuffer.reset();
    lastCopyKind = 0;
    rangeMode = rangeModeSrc;
    if (cut)
        copyFlags |= AreaFlags::ClearSource;
    rangeBuffer = Block::extractArea(rangeBlock, rangeLine0, rangeLine1 - rangeLine0 + 1, rangeTrack0,
                                     rangeTrack1 - rangeTrack0 + 1, copyFlags);
    host().clearSelection();
    if (cut) {
        a.modified = true;
        songChanged(1);
    }
}

// 0x445670
std::unique_ptr<Block> EditOps::extractRange()
{
    AppState& a = app();
    if (!a.curSong || !a.edit.rangeMarked)
        return nullptr;
    captureRange();
    return Block::extractArea(rangeBlock, rangeLine0, rangeLine1 - rangeLine0 + 1, rangeTrack0,
                              rangeTrack1 - rangeTrack0 + 1, 0);
}

// 0x4457D0
void EditOps::pasteRange()
{
    if (rangeBuffer && lastCopyKind != 1)
        pasteRangeBuffer();
    else
        pasteTrack();
}

// 0x4456C0 (not in symbols.json; the body Hex-Rays merged into 0x4457D0)
void EditOps::pasteRangeBuffer()
{
    AppState& a = app();
    if (!a.curSong)
        return;
    if (!rangeBuffer) {
        statusText(291);
        return;
    }
    SubSong& ss = *curSubSong();
    int32_t line = lockedCurrentLine(ss);
    int32_t track = a.edit.track;
    if (a.edit.rangeMarked) {
        captureRange();
        // A one-cell range marked in "both" mode is the paste point.
        if (rangeModeSrc == 3 && rangeLine0 == rangeLine1 && rangeTrack0 == rangeTrack1) {
            line = rangeLine0;
            track = rangeTrack0;
        }
    }
    uint32_t flags;
    if (rangeMode == 3)
        flags = AreaFlags::AllCmdPages;
    else
        flags = 4u * (rangeMode == 1) + 5u;   // AllCmdPages | NoCommands (notes) / NoNotes (commands)
    Block::pasteArea(rangeBuffer.get(), ss.getCurrentBlock(), line, track, flags);
    a.modified = true;
    songChanged(1);
}

// 0x4457F0
void EditOps::rangeOperation()
{
    AppState& a = app();
    if (!a.curSong || !a.edit.rangeMarked) {
        statusText(290);
        return;
    }
    captureRange();
    clearArea(*rangeBlock, rangeLine0, rangeTrack0, rangeLine1 - rangeLine0 + 1, rangeTrack1 - rangeTrack0 + 1,
              copyFlags);
    host().clearSelection();
    a.modified = true;
    songChanged(1);
}

// 0x443190 (symbols.json: unk_noreturn_443190, util). Armadillo nanomites
// replaced its conditional jumps with int3; the bytes between them give the
// structure: 0 lines / tracks mean the whole block; the walk stops at the
// block's last line / track; the single-page case clamps the cursor's
// command page to page 0 like copyArea. `this` is not used.
void EditOps::clearArea(Block& b, int32_t line, int32_t track, int32_t lines, int32_t tracks, uint32_t flags)
{
    if (!lines)
        lines = b.numLines;
    if (!tracks)
        tracks = b.numTracks;
    const int32_t cmdPage = app().edit.cmdPage;
    for (int32_t l = 0; l < lines; ++l) {
        const int32_t row = line + l;
        if (row >= b.numLines)
            break;
        for (int32_t t = 0; t < tracks; ++t) {
            const int32_t col = track + t;
            if (col >= b.numTracks)
                break;
            if (!(flags & AreaFlags::NoNotes)) {
                NoteCell& n = b.note(row, col);
                n.note = 0;
                n.instr = 0;
            }
            if (flags & AreaFlags::NoCommands)
                continue;
            if (flags & AreaFlags::AllCmdPages) {
                for (int32_t p = 0; p < b.numCmdPages; ++p) {
                    CmdCell& c = b.cmd(p, row, col);
                    c.cmd = 0;
                    c.arg1 = 0;
                    c.arg2 = 0;
                }
            } else {
                CmdCell& c = b.cmd(cmdPage >= b.numCmdPages ? 0 : cmdPage, row, col);
                c.cmd = 0;
                c.arg1 = 0;
                c.arg2 = 0;
            }
        }
    }
}

// 0x446170
void EditOps::eraseFromCursor(bool allTracks)
{
    AppState& a = app();
    if (!a.curSong)
        return;
    SubSong& ss = *curSubSong();
    std::lock_guard<std::recursive_mutex> g(a.songLock);
    Block& b = *lockedCurrentBlock(ss);
    const int32_t track = a.edit.track;
    const int32_t line = lockedCurrentLine(ss);
    const int32_t lines = b.numLines - line;
    if (!allTracks) {
        clearArea(b, line, track, lines, 1, AreaFlags::AllCmdPages);
        host().invalidateCells(track, line, track, b.numLines - 1);
    } else {
        clearArea(b, line, 0, lines, b.numTracks, AreaFlags::AllCmdPages);
        host().invalidateCells(0, line, b.numTracks - 1, b.numLines - 1);
    }
    a.modified = true;
}

// 0x4462B0
// Line k of the range (from 0) is rotated right by k mod (width + 1)
// tracks, one step at a time, notes and every command page; a diagonal
// spread of a column.
void EditOps::rotateRangeTracks()
{
    AppState& a = app();
    if (!a.curSong || !a.edit.rangeMarked)
        return;
    captureRange();
    const uint32_t width = uint32_t(rangeTrack1 - rangeTrack0);
    uint32_t rot = 0;
    Block* b = curSubSong()->getCurrentBlock();
    for (int32_t line = rangeLine0; line <= rangeLine1; ++line) {
        const uint32_t steps = rot++;
        for (uint32_t s = 0; s < steps; ++s) {
            const NoteCell last = b->note(line, rangeTrack1);
            for (int32_t t = rangeTrack1; t > rangeTrack0; --t)
                b->note(line, t) = b->note(line, t - 1);
            b->note(line, rangeTrack0) = last;
            for (int32_t p = 0; p < b->numCmdPages; ++p) {
                const CmdCell lastCmd = b->cmd(p, line, rangeTrack1);
                for (int32_t t = rangeTrack1; t > rangeTrack0; --t)
                    b->cmd(p, line, t) = b->cmd(p, line, t - 1);
                b->cmd(p, line, rangeTrack0) = lastCmd;
            }
        }
        if (rot > width)
            rot = 0;
    }
    host().clearSelection();
    a.modified = true;
    songChanged(1);
}

// 0x446610
void EditOps::fillRangeCommand(uint32_t cmd)
{
    AppState& a = app();
    if (!a.curSong)
        return;
    captureRange();
    for (int32_t t = rangeTrack0; t <= rangeTrack1; ++t) {
        for (int32_t l = rangeLine0; l <= rangeLine1; ++l) {
            CmdCell& c = rangeBlock->cmd(a.edit.cmdPage, l, t);
            c.arg1 = uint8_t(cmd >> 8);
            c.cmd = uint8_t(cmd >> 16);
            c.arg2 = uint8_t(cmd);
        }
    }
    a.modified = true;
    host().clearSelection();
    host().invalidateCells(rangeTrack0, rangeLine0, rangeTrack1, rangeLine1);
}

// 0x44E020
// startVal / endVal are the dialog's packed argument values. Per track the
// main and sub value (e.g. both nibbles) run linearly from start to end over
// the range's lines in 16.16 fixed point, rounded (+0x8000), and are laid
// into the cell per the command's argument format.
void EditOps::generateCmdSlide(int32_t cmdIndex, uint32_t startVal, uint32_t endVal)
{
    captureRange();
    if (rangeLine1 <= rangeLine0)
        return;
    const CmdDesc& d = g_cmdTable[size_t(cmdIndex)];
    const uint32_t a3 = startVal;
    const uint32_t a4 = endVal;
    int32_t from = int32_t(a3);   // main value at the first / last line
    int32_t to = int32_t(a3);
    int32_t subFrom = 0;          // second value (MED: uninitialised for formats > 8, none in the table)
    int32_t subTo = 0;
    for (int32_t track = rangeTrack0; track <= rangeTrack1; ++track) {
        switch (d.format & 0xF) {
        case 0:
            if (d.format & CmdFormat::AsWord) {
                from = int32_t(a3 & 0xFFFF);
                to = int32_t(a4 & 0xFFFF);
                subFrom = subTo = 0;
                break;
            }
            subFrom = int32_t(a3 & 0xFF);
            from = int32_t((a3 >> 8) & 0xFF);
            to = int32_t((a4 >> 8) & 0xFF);
            subTo = int32_t(a4 & 0xFF);
            break;
        case 1:
            subTo = 0;
            if (d.arg1Min >= 0) {
                from = int32_t((a3 >> 8) & 0xFF);
                to = int32_t((a4 >> 8) & 0xFF);
            } else {
                from = int8_t(a3 >> 8);
                to = int8_t(a4 >> 8);
            }
            subFrom = 0;
            break;
        case 2:
            to = d.arg1;
            subTo = d.arg2;
            from = to;
            subFrom = subTo;
            break;
        case 3:
        case 5:
            subFrom = int32_t((a3 >> 8) & 0xF);
            from = int32_t((a3 & 0xFFFF) >> 12);
            to = int32_t((a4 & 0xFFFF) >> 12);
            subTo = int32_t((a4 >> 8) & 0xF);
            break;
        case 4:
            subFrom = int32_t(a3 & 0xF);
            subTo = int32_t(a4 & 0xF);
            from = int32_t((a3 & 0xFF) >> 4);
            to = int32_t((a4 & 0xFF) >> 4);
            break;
        case 6:
        case 7:
            from = int32_t(a3 & 0xFFFF);
            to = int32_t(a4 & 0xFFFF);
            subFrom = subTo = 0;
            break;
        case 8:
            subFrom = int32_t(a3 & 0xF);
            subTo = int32_t(a4 & 0xF);
            from = int32_t((a3 & 0xFFFF) >> 4);
            to = int32_t((a4 & 0xFFFF) >> 4);
            break;
        default:
            break;
        }
        const int32_t n = rangeLine1 - rangeLine0;
        const int32_t step = ((to - from) << 16) / n;
        const int32_t subStep = ((subTo - subFrom) << 16) / n;
        int32_t sub = (subFrom << 16) + 0x8000;
        int32_t val = (from << 16) + 0x8000;
        for (int32_t line = rangeLine0; line <= rangeLine1; ++line) {
            const uint8_t fmt = d.format;
            CmdCell& c = rangeBlock->cmd(app().edit.cmdPage, line, track);
            int32_t hi = val >> 16;
            const uint8_t valB2 = uint8_t(val >> 16);
            const uint8_t subB2 = uint8_t(sub >> 16);
            const uint8_t subByte = uint8_t(sub >> 16);
            bool word = false;
            switch (fmt & 0xF) {
            case 0:
                if (fmt & CmdFormat::AsWord) {
                    word = true;
                    break;
                }
                c.cmd = d.cmd;
                c.arg1 = valB2;
                c.arg2 = subByte;
                break;
            case 1:
                c.cmd = d.cmd;
                c.arg1 = valB2;
                c.arg2 = d.arg2;
                break;
            case 2:
                c.cmd = d.cmd;
                c.arg1 = d.arg1;
                c.arg2 = d.arg2;
                break;
            case 3:
            case 5:
                c.cmd = d.cmd;
                c.arg1 = uint8_t((subB2 & 0xF) | uint8_t(valB2 << 4));
                c.arg2 = d.arg2;
                break;
            case 4:
                c.cmd = d.cmd;
                c.arg1 = d.arg1;
                c.arg2 = uint8_t((subB2 & 0xF) | uint8_t(valB2 << 4));
                break;
            case 6:
                word = true;
                break;
            case 7:
                // Only the low word changes: the high word of `hi` stays.
                hi = int32_t((uint32_t(hi) & 0xFFFF0000u) | (uint32_t(uint16_t(val >> 16)) & 0xFF80u));
                c.cmd = d.cmd;
                c.arg1 = uint8_t(hi >> 8);
                c.arg2 = uint8_t(hi);
                break;
            case 8:
                c.cmd = d.cmd;
                c.arg2 = uint8_t(uint8_t(valB2 << 4) | (subB2 & 0xF));
                c.arg1 = uint8_t(uint16_t(val >> 16) >> 4);
                break;
            default:
                break;
            }
            // Word formats; with SkipZero a zero value leaves the cell alone.
            if (word && (!(fmt & CmdFormat::SkipZero) || hi)) {
                c.cmd = d.cmd;
                c.arg1 = uint8_t(hi >> 8);
                c.arg2 = uint8_t(hi);
            }
            val += step;
            sub += subStep;
        }
    }
    app().modified = true;
    host().invalidateCells(rangeTrack0, rangeLine0, rangeTrack1, rangeLine1);
}

// 0x44E640 (__stdcall: no object)
// MED's Amiga-style slide amounts: the period difference between the two
// notes (3579545 / frequency) in 1/256 ticks, spread over the lines in
// 16.16, quantised per line to whole ticks-per-line units (minus the first
// tick in slide mode, SubSong flags & 2).
void EditOps::makePortamentoSlide(bool pitchSlide)
{
    AppState& a = app();
    if (!a.curSong)
        return;
    Song& song = *a.curSong;
    SubSong& ss = *curSubSong();
    Block* b = lockedCurrentBlock(ss);
    const int32_t cur = lockedCurrentLine(ss);
    uint32_t ticks = uint32_t(ss.tempo.ticksPerLine) << 8;
    const int32_t track = a.edit.track;
    bool noteWritten = false;
    if (ss.flags & 2)
        ticks -= 256;
    const uint32_t ticksAll = ticks;
    if (!ticks)
        return;
    const uint32_t half = ticks >> 1;

    // The note above: from the cursor line (pitch slide) or the line above it.
    int32_t from = cur;
    if (!pitchSlide) {
        if (from == 0)
            return;
        --from;
    }
    for (;;) {
        const NoteCell& c = b->note(from, track);
        if (c.note && c.note <= 0x84)
            break;
        if (from-- == 0)
            return;
    }
    const NoteCell src = b->note(from, track);
    const uint32_t srcInstr = src.instr ? uint32_t(src.instr - 1) : uint32_t(song.curInstrument);

    // The note below: from the line after the cursor (pitch slide) or the
    // cursor line.
    int32_t to = pitchSlide ? cur + 1 : cur;
    if (to >= b->numLines)
        return;
    for (;;) {
        const NoteCell& c = b->note(to, track);
        if (c.note && c.note <= 0x84)
            break;
        if (++to >= b->numLines)
            return;
    }
    const NoteCell target = b->note(to, track);
    int32_t last = to;
    if (pitchSlide)
        last = --to;
    const uint32_t dstInstr = target.instr ? uint32_t(target.instr - 1) : srcInstr;

    const uint32_t f1 = uint32_t(a.player->getNoteFrequency(src.note, song.instrument(srcInstr)));
    const uint32_t f2 = uint32_t(a.player->getNoteFrequency(target.note, song.instrument(dstInstr)));
    // MED divided without a check (a 0 frequency raised an exception).
    if (!f1 || !f2)
        return;
    int32_t diff = int32_t(3579545u / f1 - 3579545u / f2);
    bool down = false;
    if (diff < 0) {
        down = true;
        diff = -diff;
    }
    // Tone portamento: the target note moves to the first line that gets a
    // command (written below).
    if (!pitchSlide) {
        NoteCell& t = b->note(to, track);
        t.note = 0;
        t.instr = 0;
    }
    const int32_t step = (diff << 16) / (to - cur + 1);
    int32_t acc = 0;
    uint32_t done = 0;
    for (int32_t line = cur; line <= last; ++line) {
        acc += step;
        CmdCell& c = b->cmd(a.edit.cmdPage, line, track);
        uint32_t q = (half + uint32_t(acc) - done) / ticks;
        uint32_t qt = ticks * q;
        done += ticks * q;
        if (q) {
            if (pitchSlide) {
                c.cmd = uint8_t(down + 1);
            } else {
                // On the last line MED adds the remainder with a growing
                // increment (kept as it is).
                if (line == last && done < uint32_t(acc)) {
                    ticks = ticksAll;
                    do {
                        done += qt;
                        q = (q & 0xFFFF0000u) | uint16_t(q + 1);
                        qt += ticksAll;
                    } while (done < uint32_t(acc));
                } else {
                    ticks = ticksAll;
                }
                if (!noteWritten) {
                    b->note(line, track) = target;
                    noteWritten = true;
                }
                c.cmd = 3;
            }
            c.arg2 = uint8_t(q);
            c.arg1 = uint8_t(q >> 8);
        } else {
            c.cmd = 0;
            c.arg1 = 0;
            c.arg2 = 0;
        }
    }
    host().invalidateCells(track, cur, track, last);
    a.modified = true;
}

} // namespace med
