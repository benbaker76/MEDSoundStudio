// The tracker's block edit commands and cell writers (free functions in
// MED.exe, med/BlockEdit.h).
#include "med/BlockEdit.h"

#include "EditHelpers.h"
#include "med/Config.h"
#include "med/EditOps.h"
#include "med/ScanRangeOp.h"

#include <mutex>

namespace med {

using namespace ops;

namespace {

int32_t lockedBlockIndex(SubSong& ss)
{
    std::lock_guard<std::recursive_mutex> g(ss.position.lock);
    return ss.position.block;
}

int32_t lockedLine(SubSong& ss)
{
    std::lock_guard<std::recursive_mutex> g(ss.position.lock);
    return ss.position.line;
}

// The cell writers and find functions did not check for a song (MED would
// fault); the port returns null instead.
Block* currentBlockOrNull()
{
    AppState& a = app();
    if (!a.curSong || !a.curSong->curSubSong)
        return nullptr;
    SubSong& ss = *a.curSong->curSubSong;
    return blockAt(ss, uint32_t(lockedBlockIndex(ss)));
}

} // namespace

// 0x4458A0
void edit_splitBlock()
{
    AppState& a = app();
    if (!a.curSong)
        return;
    std::lock_guard<std::recursive_mutex> g(a.songLock);
    SubSong& ss = *curSubSong();
    const int32_t line = lockedLine(ss);
    const int32_t blockIdx = lockedBlockIndex(ss);
    Block* b = blockAt(ss, uint32_t(blockIdx));
    if (!line || line >= b->numLines)
        return;
    auto nb = std::make_unique<Block>(b->numLines - line, b->numTracks, b->numCmdPages);
    Block::copyArea(b, line, 0, nb.get(), 0, 0, 0, 0, AreaFlags::AllCmdPages);
    ss.insertBlock(std::move(nb), uint32_t(blockIdx + 1));
    b->resize(line, 0);
    a.modified = true;
    songChanged(1);
}

// 0x445A60
void edit_joinWithNextBlock()
{
    AppState& a = app();
    if (!a.curSong)
        return;
    SubSong& ss = *curSubSong();
    std::lock_guard<std::recursive_mutex> g(a.songLock);
    const uint32_t idx = uint32_t(lockedBlockIndex(ss));
    const uint32_t count = uint32_t(ss.blocks.size());
    if (idx >= count - 1) {
        statusText(292);
        return;
    }
    Block* b = blockAt(ss, idx);
    Block* next = blockAt(ss, idx + 1);
    const int32_t nextLines = next->numLines;
    const int32_t lines = b->numLines;
    if (nextLines + lines > MaxBlockLines) {
        statusText(293);
        return;
    }
    b->resize(nextLines + lines, 0);
    Block::copyArea(next, 0, 0, b, lines, 0, 0, 0, AreaFlags::AllCmdPages);
    ss.deleteBlock(idx + 1);
    a.modified = true;
    songChanged(1);
}

// 0x445C40
// Moves the lines from the cursor down by one with a backwards copy of the
// current command page only (flags 2) and clears the source as it goes. On
// the last line the count passed is 0, which copyArea reads as "all lines"
// (forwards): the cursor line moves down and is then cleared again, so the
// block ends with two empty lines.
void edit_insertLine()
{
    AppState& a = app();
    if (!a.curSong)
        return;
    SubSong& ss = *curSubSong();
    std::lock_guard<std::recursive_mutex> g(a.songLock);
    Block* b = blockAt(ss, uint32_t(lockedBlockIndex(ss)));
    const int32_t lines = b->numLines;
    if (lines < MaxBlockLines) {
        b->resize(lines + 1, 0);
        const int32_t line = lockedLine(ss);
        Block::copyArea(b, line, 0, b, line + 1, 0, line - lines + 1, 0, AreaFlags::ClearSource);
        songChanged(1);
        a.modified = true;
    }
}

// 0x445D70
void edit_deleteLine()
{
    AppState& a = app();
    if (!a.curSong)
        return;
    SubSong& ss = *curSubSong();
    std::lock_guard<std::recursive_mutex> g(a.songLock);
    Block* b = blockAt(ss, uint32_t(lockedBlockIndex(ss)));
    if (b->numLines > 1) {
        const int32_t dst = lockedLine(ss);
        const int32_t src = lockedLine(ss);
        Block::copyArea(b, src + 1, 0, b, dst, 0, 0, 0, AreaFlags::AllCmdPages);
        b->resize(b->numLines - 1, 0);
        ss.validatePosition();
        a.modified = true;
    }
    songChanged(1);
}

// 0x445EC0
// Only blocks wider than the cursor track are touched. Insert: one track
// more (up to 64; at 64 the last track is lost), the tracks from the cursor
// right by one (backwards copy, cursor track cleared). Delete: the tracks
// right of the cursor left by one, one track less (at least 1).
void edit_insertDeleteTrack(bool allBlocks, bool insert)
{
    AppState& a = app();
    if (!a.curSong)
        return;
    SubSong& ss = *curSubSong();
    std::lock_guard<std::recursive_mutex> g(a.songLock);
    const int32_t track = a.edit.track;
    uint32_t i = 0;
    uint32_t last;
    if (allBlocks) {
        last = uint32_t(ss.blocks.size()) - 1;
    } else {
        i = uint32_t(lockedBlockIndex(ss));
        last = i;
    }
    for (;;) {
        Block* b = blockAt(ss, i);
        const int32_t tracks = b->numTracks;
        if (tracks > track) {
            if (insert) {
                if (tracks < MaxTracks)
                    b->resize(0, tracks + 1);
                Block::copyArea(b, 0, track, b, 0, track + 1, 0, track - b->numTracks,
                                AreaFlags::AllCmdPages | AreaFlags::ClearSource);
            } else {
                Block::copyArea(b, 0, track + 1, b, 0, track, 0, 0,
                                AreaFlags::AllCmdPages | AreaFlags::ClearSource);
                if (b->numTracks > 1)
                    b->resize(0, b->numTracks - 1);
            }
        }
        if (++i > last)
            break;
    }
    a.modified = true;
    songChanged(1);
}

// 0x446040
void edit_insertDeleteLineInTrack(bool del)
{
    AppState& a = app();
    if (!a.curSong)
        return;
    SubSong& ss = *curSubSong();
    std::lock_guard<std::recursive_mutex> g(a.songLock);
    Block* b = blockAt(ss, uint32_t(lockedBlockIndex(ss)));
    const int32_t track = a.edit.track;
    const int32_t line = lockedLine(ss);
    const uint32_t flags = AreaFlags::AllCmdPages | AreaFlags::ClearSource;
    if (del)
        Block::copyArea(b, line + 1, track, b, line, track, 0, 1, flags);
    else
        Block::copyArea(b, line, track, b, line + 1, track, line - b->numLines + 1, 1, flags);
    a.modified = true;
    host().invalidateCells(track, line, track, b->numLines - 1);
}

// 0x4466E0
// From the bottom up, line k moves to k * factor (clearing its old place);
// the first step copies to the line past the end, i.e. only clears.
void edit_expandBlock(uint32_t factor)
{
    AppState& a = app();
    if (!a.curSong)
        return;
    SubSong& ss = *curSubSong();
    Block* b = blockAt(ss, uint32_t(lockedBlockIndex(ss)));
    int32_t lines = int32_t(factor * uint32_t(b->numLines));
    if (lines > MaxBlockLines) {
        statusText(641);
        return;
    }
    b->resize(lines, 0);
    for (; lines > 0; --lines) {
        if (!(uint32_t(lines) % factor))
            Block::copyArea(b, int32_t(uint32_t(lines) / factor), 0, b, lines, 0, 1, 0,
                            AreaFlags::AllCmdPages | AreaFlags::ClearSource);
    }
    a.modified = true;
    songChanged(1);
}

// 0x4467D0
void edit_shrinkBlock(uint32_t factor)
{
    AppState& a = app();
    if (!a.curSong)
        return;
    // MED divided without a check (factor 0 raised an exception).
    if (!factor)
        return;
    SubSong& ss = *curSubSong();
    Block* b = blockAt(ss, uint32_t(lockedBlockIndex(ss)));
    const int32_t newLines = int32_t(uint32_t(b->numLines) / factor);
    if (uint32_t(b->numLines) % factor) {
        statusText(642);
        return;
    }
    if (b->numLines < 2) {
        statusText(643);
        return;
    }
    int32_t src = 0;
    for (int32_t dst = 0; dst < newLines; ++dst) {
        Block::copyArea(b, src, 0, b, dst, 0, 1, 0, AreaFlags::AllCmdPages);
        src += int32_t(factor);
    }
    b->resize(newLines, 0);
    curSubSong()->validatePosition();
    a.modified = true;
    songChanged(1);
}

// 0x446920 (MED: edit_runScanOp(op, scopeCtrlId), the scope read from the
// control with message 0x502)
// A marked range in mode 2 (commands only) runs nothing; any other scope
// byte than 0..3 runs nothing either. SongChanged in every case.
void edit_runScanOp(ScanRangeOp& op, int32_t scope)
{
    AppState& a = app();
    if (!a.curSong)
        return;
    op.instrumentFilter = scope >= 0 ? 0 : a.curSong->curInstrument + 1;
    if (a.edit.rangeMarked) {
        if (a.edit.rangeMode != 2) {
            int32_t t0, l0, t1, l1;
            Block* b = trackerSelection(t0, l0, t1, l1);
            op.scanRange(*b, t0, l0, t1, l1);
        }
    } else {
        switch (int8_t(scope)) {
        case 0:
            op.scan(*a.curSong);
            break;
        case 1:
            op.scan(*curSubSong());
            break;
        case 2:
            op.ScanBlock::scanBlock(*curSubSong()->getCurrentBlock());
            break;
        case 3: {
            const int32_t track = a.edit.track;
            op.ScanTrack::scanTrack(*curSubSong()->getCurrentBlock(), track);
            break;
        }
        default:
            break;
        }
    }
    songChanged(1);
}

namespace {

// The find hit: edit position, cursor track and command page there.
bool findGoTo(SubSong& ss, uint32_t block, int32_t line, int32_t track, int32_t page)
{
    PlayPosition p(ss.position);
    p.setBlockAndLine(int(block), line);
    ss.setPosition(p);
    host().setCurrentTrack(track);
    host().setCmdPage(page);
    host().notify(MainMsg::RefreshPosition, 0, 0);
    return true;
}

bool findAt(SubSong& ss, uint32_t block, int32_t line, int32_t track)
{
    const EditOps& e = *app().editOps;
    Block* b = blockAt(ss, block);
    for (int32_t page = 0; page < b->numCmdPages; ++page) {
        if (noteCellMatches(e.findCmd, e.findMask, b->cmd(page, line, track), e.findNote, b->note(line, track)))
            return findGoTo(ss, block, line, track, page);
    }
    return false;
}

} // namespace

// 0x446B20
// Upwards through the cursor track, then each track to the left from its
// last line, then the previous blocks from their last track; the cursor
// cell itself is not tested.
bool edit_findPrevious()
{
    if (!currentBlockOrNull())
        return false;
    SubSong& ss = *curSubSong();
    uint32_t block = uint32_t(lockedBlockIndex(ss));
    int32_t line = lockedLine(ss);
    int32_t track = app().edit.track;
    for (;;) {
        while (line) {
            --line;
            if (findAt(ss, block, line, track))
                return true;
        }
        if (track) {
            --track;
        } else if (block) {
            --block;
            track = blockAt(ss, block)->numTracks - 1;
        } else {
            statusText(393);
            return false;
        }
        line = blockAt(ss, block)->numLines - 1;
        if (findAt(ss, block, line, track))
            return true;
    }
}

// 0x446D90
bool edit_findNext()
{
    if (!currentBlockOrNull())
        return false;
    SubSong& ss = *curSubSong();
    uint32_t block = uint32_t(lockedBlockIndex(ss));
    int32_t line = lockedLine(ss);
    int32_t track = app().edit.track;
    for (;;) {
        while (line < blockAt(ss, block)->numLines - 1) {
            ++line;
            if (findAt(ss, block, line, track))
                return true;
        }
        if (track < blockAt(ss, block)->numTracks - 1) {
            ++track;
        } else if (block < uint32_t(ss.blocks.size()) - 1) {
            ++block;
            track = 0;
        } else {
            statusText(393);
            return false;
        }
        line = 0;
        if (findAt(ss, block, line, track))
            return true;
    }
}

namespace {

void transposeRun(ScanRangeTranspose& op, int32_t scope)
{
    op.outOfRangeMode = Config::getValue(cfg::TransposeOutOfRangeNotes);
    edit_runScanOp(op, scope);
}

} // namespace

// 0x447010
void edit_octaveUp(int32_t scope)
{
    ScanRangeOctaveUp op;
    transposeRun(op, scope);
}

// 0x447060
void edit_octaveDown(int32_t scope)
{
    ScanRangeOctaveDown op;
    transposeRun(op, scope);
}

// 0x4470B0
void edit_halfstepUp(int32_t scope)
{
    ScanRangeHalfstepUp op;
    transposeRun(op, scope);
}

// 0x447100
void edit_halfstepDown(int32_t scope)
{
    ScanRangeHalfstepDown op;
    transposeRun(op, scope);
}

// 0x447160
void edit_grabFindPattern()
{
    Block* b = currentBlockOrNull();
    if (!b)
        return;
    AppState& a = app();
    SubSong& ss = *curSubSong();
    const int32_t track = a.edit.track;
    a.editOps->findNote = b->note(lockedLine(ss), track);
    a.editOps->findCmd = b->cmd(a.edit.cmdPage, lockedLine(ss), a.edit.track);
    a.editOps->findMask = 0;
    host().refreshControl(1353);
}

// 0x447270
void edit_grabReplacePattern()
{
    Block* b = currentBlockOrNull();
    if (!b)
        return;
    AppState& a = app();
    SubSong& ss = *curSubSong();
    const int32_t track = a.edit.track;
    a.editOps->replaceNote = b->note(lockedLine(ss), track);
    a.editOps->replaceCmd = b->cmd(a.edit.cmdPage, lockedLine(ss), a.edit.track);
    a.editOps->replaceMask = 0;
    host().refreshControl(1352);
}

// 0x4473A0
void edit_replaceAll(int32_t scope)
{
    EditOps& e = *app().editOps;
    ScanRangeReplaceNote op(&e.findNote, &e.findCmd, &e.replaceNote, &e.replaceCmd, e.findMask, e.replaceMask);
    edit_runScanOp(op, scope);
}

// 0x4AE040
void editor_setNoteAt(uint8_t note, int32_t line, int32_t track, uint8_t instr, int32_t volume)
{
    Block* b = currentBlockOrNull();
    if (!b)
        return;
    NoteCell& n = b->note(line, track);
    n.note = note;
    n.instr = instr;
    if (volume != 127) {
        CmdCell& c = b->cmd(0, line, track);
        c.cmd = 0x0C;
        c.arg1 = uint8_t(volume);
        c.arg2 = 0;
    }
    app().modified = true;
}

// 0x4AE150 (packedCmd in ebx)
void editor_setCmdAt(uint32_t packedCmd, int32_t line, int32_t track, int32_t page)
{
    Block* b = currentBlockOrNull();
    if (!b)
        return;
    CmdCell& c = b->cmd(page, line, track);
    c.cmd = uint8_t(packedCmd >> 16);
    c.arg1 = uint8_t(packedCmd >> 8);
    c.arg2 = uint8_t(packedCmd);
    app().modified = true;
}

// 0x4AE1F0
void editor_setNibbleAt(uint8_t value, int32_t line, int32_t track, int32_t page, int32_t column)
{
    Block* b = currentBlockOrNull();
    if (!b)
        return;
    NoteCell& n = b->note(line, track);
    CmdCell& c = b->cmd(page, line, track);
    const uint8_t hi = uint8_t(value << 4);
    switch (column) {
    case 1:
        n.instr = uint8_t(hi | (n.instr & 0x0F));
        break;
    case 2:
        n.instr = uint8_t(value | (n.instr & 0xF0));
        break;
    case 3:
        c.cmd = uint8_t(hi | (c.cmd & 0x0F));
        break;
    case 4:
        c.cmd = uint8_t(value | (c.cmd & 0xF0));
        break;
    case 5:
        c.arg1 = uint8_t(hi | (c.arg1 & 0x0F));
        break;
    case 6:
        c.arg1 = uint8_t(value | (c.arg1 & 0xF0));
        break;
    case 7:
        c.arg2 = uint8_t((c.arg2 & 0x0F) | hi);
        break;
    case 8:
        c.arg2 = uint8_t(value | (c.arg2 & 0xF0));
        break;
    default:
        break;
    }
    app().modified = true;
}

} // namespace med
