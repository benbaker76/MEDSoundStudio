// core.ops internals shared by EditOps.cpp and BlockEdit.cpp: what MED's
// edit operations repeated inline (current block lookup under the position
// lock, TrackerWin::getSelection, the SongChanged message, timed status
// text).
#pragma once

#include "med/AppState.h"
#include "med/Host.h"
#include "med/Song.h"

#include <cstdint>

namespace med::ops {

// app().curSong->curSubSong (callers check curSong first, as MED did).
inline SubSong* curSubSong()
{
    return app().curSong->curSubSong;
}

// MED's inline `idx < blocks.size() ? blocks[idx] : nullptr`.
inline Block* blockAt(SubSong& ss, uint32_t idx)
{
    return idx < ss.blocks.size() ? ss.blocks[idx].get() : nullptr;
}

// TrackerWin::getSelection (0x4AA510): the marked rectangle with its far
// corner clamped to the block (the near corner is not), and the block. The
// tracker shows the current block, so that is the block here.
inline Block* trackerSelection(int32_t& t0, int32_t& l0, int32_t& t1, int32_t& l1)
{
    Block* b = curSubSong()->getCurrentBlock();
    const EditCursor& e = app().edit;
    t0 = e.rangeTrack0 < b->numTracks - 1 ? e.rangeTrack0 : b->numTracks - 1;
    t1 = e.rangeTrack1 < b->numTracks - 1 ? e.rangeTrack1 : b->numTracks - 1;
    l0 = e.rangeLine0 < b->numLines - 1 ? e.rangeLine0 : b->numLines - 1;
    l1 = e.rangeLine1 < b->numLines - 1 ? e.rangeLine1 : b->numLines - 1;
    return b;
}

// SendMessageA(mainWnd, 0x8101, 0, lParam).
inline void songChanged(intptr_t lParam)
{
    host().notify(MainMsg::SongChanged, 0, lParam);
}

// statusbar_showTimed(loadStr(id)) (0x4B44E0).
inline void statusText(int id)
{
    host().showStatusTimed(loadStr(id));
}

} // namespace med::ops
