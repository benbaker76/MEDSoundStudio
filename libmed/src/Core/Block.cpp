// Block (pattern) methods classified core.song. copyArea / extractArea /
// pasteArea are core.ops' (src/Ops/), markAllEmpty io.formats'.
#include "med/AppState.h"
#include "med/Host.h"
#include "med/Player.h"
#include "med/Song.h"

#include <algorithm>
#include <mutex>

namespace med {

namespace {

// 0x4B3810 (app, nanomite-damaged; read from the bytes): the current
// sub-song's position, then the player's while it plays, are validated
// after a block changed size.
void validateCurrentPositions()
{
    AppState& a = app();
    if (a.curSong && a.curSong->curSubSong)
        a.curSong->curSubSong->validatePosition();
    if (a.player && a.player->playing)
        a.player->playPos.validate();
}

} // namespace

// 0x4339C0 (loc_): MED's Block has no default constructor; cells and
// command pages zeroed, no name.
Block::Block(int lines, int tracks, int pages)
    : numLines(lines), numTracks(tracks), numCmdPages(pages)
{
    const size_t cells = size_t(lines) * size_t(tracks);
    notes.assign(cells, NoteCell{});
    cmdPages.assign(size_t(pages), std::vector<CmdCell>(cells));
}

// 0x433B80
void Block::setName(const std::string& n)
{
    name = n;
    host().notify(MainMsg::StatusRefresh);
}

// 0x433E70
int Block::effectiveInstr(int line, int track) const
{
    for (int l = line; l >= 0; --l) {
        const NoteCell& c = notes[size_t(l) * size_t(numTracks) + size_t(track)];
        if (c.instr)
            return c.instr;
    }
    return 0;
}

// 0x433EB0: the new page table is built outside the lock; only the swap
// is done under the song lock (the mixer reads the pages while rendering).
void Block::setNumCmdPages(int n)
{
    if (numCmdPages == n || n <= 0)
        return;
    std::vector<std::vector<CmdCell>> pages(static_cast<size_t>(n));
    const int keep = std::min(numCmdPages, n);
    for (int i = 0; i < keep; ++i)
        pages[size_t(i)] = std::move(cmdPages[size_t(i)]);
    const size_t cells = size_t(numLines) * size_t(numTracks);
    for (int i = numCmdPages; i < n; ++i)
        pages[size_t(i)].assign(cells, CmdCell{});
    std::lock_guard<std::recursive_mutex> g(app().songLock);
    cmdPages = std::move(pages);
    numCmdPages = n;
}

// 0x433BD0 (loc_, Armadillo nanomites replace its branches; reconstructed
// from the remaining code: allocation of lines * tracks cells and pages,
// copy of the overlapping rectangle, swap under app().songLock, 0x4B3810).
void Block::resize(int lines, int tracks)
{
    if (lines == 0)
        lines = numLines;
    if (tracks == 0)
        tracks = numTracks;
    if (lines == numLines && tracks == numTracks)
        return;

    const size_t cells = size_t(lines) * size_t(tracks);
    std::vector<NoteCell> newNotes(cells);
    std::vector<std::vector<CmdCell>> newPages(static_cast<size_t>(numCmdPages), std::vector<CmdCell>(cells));
    const int copyLines = std::min(lines, numLines);
    const int copyTracks = std::min(tracks, numTracks);
    for (int l = 0; l < copyLines; ++l) {
        for (int t = 0; t < copyTracks; ++t) {
            const size_t dst = size_t(l) * size_t(tracks) + size_t(t);
            const size_t src = size_t(l) * size_t(numTracks) + size_t(t);
            newNotes[dst] = notes[src];
            for (int p = 0; p < numCmdPages; ++p)
                newPages[size_t(p)][dst] = cmdPages[size_t(p)][src];
        }
    }

    std::lock_guard<std::recursive_mutex> g(app().songLock);
    notes = std::move(newNotes);
    cmdPages = std::move(newPages);
    numLines = lines;
    numTracks = tracks;
    validateCurrentPositions();
}

} // namespace med
