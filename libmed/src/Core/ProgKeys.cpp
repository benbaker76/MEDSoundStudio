// ProgKeys (the 12 programmable keys, app().progKeys) methods classified
// core.song. load / save (ProgKeys.cfg) are io.config's.
#include "med/ProgKeys.h"

#include "med/AppState.h"
#include "med/Config.h"
#include "med/Host.h"
#include "med/Player.h"
#include "med/ScanRangeOp.h"

#include <mutex>

namespace med {

namespace {

// The block and line under the tracker cursor of the current sub-song
// (MED reads them unchecked: a missing sub-song or block crashes MED).
struct Cursor {
    Block* block = nullptr;
    int line = 0;
};

Cursor cursorCell()
{
    Cursor c;
    Song* song = app().curSong.get();
    SubSong* ss = song ? song->curSubSong : nullptr;
    if (!ss)
        return c;
    c.block = ss->getCurrentBlock();
    c.line = ss->getCurrentLine();
    return c;
}

NoteCell toNote(uint16_t v)
{
    NoteCell n;
    n.note = uint8_t(v & 0xFF);
    n.instr = uint8_t(v >> 8);
    return n;
}

CmdCell toCmd(uint32_t v)
{
    CmdCell c;
    c.cmd = uint8_t(v);
    c.arg1 = uint8_t(v >> 8);
    c.arg2 = uint8_t(v >> 16);
    c.pad = uint8_t(v >> 24);
    return c;
}

} // namespace

// 0x470430
ProgKeys::ProgKeys()
{
    curKey = 0;
    // MED's load ran in a try block (state 0 at 0x470430) whose handler
    // dropped the error: no ProgKeys.cfg (or a bad one) leaves the keys empty.
    // (added by ui-dlg-settings: the constructor threw without one)
    try {
        load("ProgKeys.cfg");
    } catch (...) {
    }
}

// 0x46F580
void ProgKeys::setRange(int key, std::unique_ptr<Block> r)
{
    rangeFlags[size_t(key)] = true;
    ranges[size_t(key)] = std::move(r);
}

// 0x46F5D0
void ProgKeys::setRangeCurrent(std::unique_ptr<Block> r)
{
    setRange(curKey, std::move(r));
}

// 0x46F620
void ProgKeys::clearRange(int key)
{
    rangeFlags[size_t(key)] = false;
    ranges[size_t(key)].reset();
}

// 0x46F660
void ProgKeys::clearRangeCurrent()
{
    clearRange(curKey);
}

// 0x470890: edit mode (cfg 1701) writes at the cursor; otherwise a note key
// only previews its note. MED's preview test reads the CURRENT key's mask,
// not `key`'s (kept): bits 0x1C0 set there suppress the preview.
void ProgKeys::apply(int key)
{
    AppState& a = app();
    const int track = a.edit.track;
    if (Config::getValue(1701)) {
        const Cursor c = cursorCell();
        if (!c.block)
            return;
        const int line = c.line;
        if (rangeFlags[size_t(key)]) {
            const Block* r = ranges[size_t(key)].get();
            Block::pasteArea(ranges[size_t(key)].get(), c.block, line, track, 1);
            if (r)
                host().invalidateCells(track, line, r->numTracks + track - 1, r->numLines + line - 1);
        } else {
            const NoteCell srcNote = toNote(notes[size_t(key)]);
            const CmdCell srcCmd = toCmd(cmds[size_t(key)]);
            NoteCell& dst = c.block->note(line, track);
            noteCellApplyReplace(srcNote, srcCmd, dst, c.block->cmd(a.edit.cmdPage, line, track),
                                 uint16_t(masks[size_t(key)]));
            host().invalidateCells(track, line, track, line);
            const int instr = dst.instr ? int(dst.instr) - 1 : (a.curSong ? a.curSong->curInstrument : 0);
            if (a.player)
                a.player->queueNote(a.curSong.get(), dst.note, track, instr);
            host().advanceAfterNoteEntry(line, track, 0);
        }
        a.modified = true;
    } else if (!rangeFlags[size_t(key)] && (masks[size_t(curKey)] & 0x1C0) == 0) {
        const NoteCell n = toNote(notes[size_t(key)]);
        if (a.player)
            a.player->queueNote(a.curSong.get(), n.note, track, int(n.instr) - 1);
    }
}

// 0x4701B0 (symbols: ProgKeys::clearCurrentKey). MED left the command
// cell's top byte as stack garbage; it is 0 here.
void progKeysClearCurrent()
{
    ProgKeys* pk = app().progKeys.get();
    if (!pk)
        return;
    const size_t k = size_t(pk->curKey);
    pk->notes[k] = 0;
    pk->cmds[k] = 0;
    pk->masks[k] = 0;
    pk->clearRange(pk->curKey);
    host().refreshControl(1394);
}

// 0x470760 (symbols: ProgKeys::grabFromCursor)
void progKeysGrabFromCursor(int key)
{
    AppState& a = app();
    if (!a.curSong)
        return;
    ProgKeys* pk = a.progKeys.get();
    const Cursor c = cursorCell();
    if (!pk || !c.block)
        return;
    const int track = a.edit.track;
    const NoteCell& n = c.block->note(c.line, track);
    const CmdCell& cmd = c.block->cmd(a.edit.cmdPage, c.line, track);
    pk->notes[size_t(key)] = uint16_t(n.note | (n.instr << 8));
    pk->cmds[size_t(key)] = uint32_t(cmd.cmd) | (uint32_t(cmd.arg1) << 8) | (uint32_t(cmd.arg2) << 16) |
                            (uint32_t(cmd.pad) << 24);
    pk->masks[size_t(key)] = 0;
    pk->clearRange(key);
    host().refreshControl(1394);
}

} // namespace med
