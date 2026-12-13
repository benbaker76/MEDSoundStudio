// Block rectangle copies: the core of every tracker edit operation
// (classified core.ops, declared in med/Song.h). Block::resize (0x433BD0)
// is core.song's (src/Core/Block.cpp).
#include "med/Song.h"

#include "med/AppState.h"

#include <algorithm>

namespace med {

// 0x442E70
// lines / tracks 0 mean "all of src"; a negative count walks that dimension
// backwards so that an overlapping copy inside one block (insert line /
// track) does not overwrite cells before reading them. In the backwards
// line walk MED starts one line past the clipped count, so the first step
// may read one line beyond the source: notes read there are 0, and the
// destination is skipped when it falls outside its block.
void Block::copyArea(Block* src, int srcLine, int srcTrack, Block* dst, int dstLine, int dstTrack, int lines,
                     int tracks, unsigned flags)
{
    int lineDir = 1;
    int trackDir = 1;
    if (!lines)
        lines = src->numLines;
    if (!tracks)
        tracks = src->numTracks;
    if (lines < 0) {
        lines = -lines;
        lineDir = -1;
    }
    if (tracks < 0) {
        tracks = -tracks;
        trackDir = -1;
    }
    const int lineCount = std::min(lines, src->numLines - srcLine);
    int trackCount = std::min(tracks, src->numTracks - srcTrack);
    trackCount = std::min(trackCount, dst->numTracks - dstTrack);

    int l = 0;
    int lEnd = lineCount;
    if (lineDir < 0) {
        l = lineCount;
        lEnd = -1;
    }
    // MED's loops test with !=: a negative count (a start past the block's
    // end) would never terminate there. The port does nothing instead.
    if (l != lEnd && (lineCount < 0 || trackCount < 0))
        return;

    const int cmdPage = app().edit.cmdPage;
    for (; l != lEnd; l += lineDir) {
        const int sRow = srcLine + l;
        const int dRow = dstLine + l;
        const bool srcIn = sRow >= 0 && sRow < src->numLines;
        const bool dstIn = dRow >= 0 && dRow < dst->numLines;
        int t = 0;
        int tEnd = trackCount;
        if (trackDir < 0) {
            t = trackCount - 1;
            tEnd = -1;
        }
        for (; t != tEnd; t += trackDir) {
            const int sTrack = srcTrack + t;
            const int dTrack = dstTrack + t;
            if (!(flags & 4)) {
                NoteCell n{};
                if (srcIn) {
                    NoteCell& s = src->note(sRow, sTrack);
                    n = s;
                    if (flags & 2) {
                        s.instr = 0;
                        s.note = 0;
                    }
                }
                if (dstIn)
                    dst->note(dRow, dTrack) = n;
            }
            if (flags & 8)
                continue;
            // MED read the source command cell without a range check (one
            // line past the block in the backwards case); the port reads an
            // empty cell there and clears nothing.
            if (flags & 1) {
                for (int i = 0; i < std::min(src->numCmdPages, dst->numCmdPages); ++i) {
                    if (dstIn)
                        dst->cmd(i, dRow, dTrack) = srcIn ? src->cmd(i, sRow, sTrack) : CmdCell{};
                    if ((flags & 2) && srcIn) {
                        CmdCell& c = src->cmd(i, sRow, sTrack);
                        c.cmd = 0;
                        c.arg1 = 0;
                        c.arg2 = 0;
                    }
                }
            } else {
                const int sp = cmdPage >= src->numCmdPages ? 0 : cmdPage;
                const int dp = cmdPage >= dst->numCmdPages ? 0 : cmdPage;
                if (dstIn)
                    dst->cmd(dp, dRow, dTrack) = srcIn ? src->cmd(sp, sRow, sTrack) : CmdCell{};
                if ((flags & 2) && srcIn) {
                    CmdCell& c = src->cmd(sp, sRow, sTrack);
                    c.cmd = 0;
                    c.arg1 = 0;
                    c.arg2 = 0;
                }
            }
        }
    }
}

// 0x4432D0
// The rectangle is clipped to src; flags & 1 gives the new block all of
// src's command pages (else one). Note that a clipped count of 0 reaches
// copyArea as "all".
std::unique_ptr<Block> Block::extractArea(Block* src, int line, int lines, int track, int tracks, unsigned flags)
{
    const int numLines = src->numLines;
    const int numTracks = src->numTracks;
    const int numPages = src->numCmdPages;
    if (line >= numLines)
        return nullptr;
    int t = tracks;
    if (track + tracks > numTracks)
        t = numTracks - track;
    int n = lines;
    if (line + lines > numLines)
        n = numLines - line;
    auto b = std::make_unique<Block>(n, t, (flags & 1) ? numPages : 1);
    copyArea(src, line, track, b.get(), 0, 0, n, t, flags);
    return b;
}

// 0x4433B0
// A single-page source never pastes "all pages". Flag 0x10 pastes track by
// track (stopping at dst's last track).
void Block::pasteArea(Block* src, Block* dst, int dstLine, int dstTrack, unsigned flags)
{
    unsigned f = flags;
    if (src->numCmdPages < 2)
        f &= ~1u;
    if (!(f & 0x10)) {
        copyArea(src, 0, 0, dst, dstLine, dstTrack, 0, 0, f);
        return;
    }
    for (int i = 0; i < src->numTracks; ++i) {
        if (i + dstTrack >= dst->numTracks)
            break;
        copyArea(src, 0, i, dst, dstLine, i + dstTrack, 0, 1, f);
    }
}

} // namespace med
