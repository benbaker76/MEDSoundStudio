// The Scan* visitor walks (ScanTrack / ScanBlock / ScanSubSong / ScanSong).
#include "med/ScanBlock.h"

#include "med/Song.h"

namespace med {

// 0x433840 (symbols: ScanBlock::scanRange)
// The outer loop runs over tracks, the inner over lines; both stop at the
// block's edge. currentInstr restarts at 0 for each track.
void ScanTrack::scanRange(Block& b, int32_t trk0, int32_t line0, int32_t trk1, int32_t line1)
{
    for (int32_t track = trk0; track <= trk1; ++track) {
        if (track >= b.numTracks)
            break;
        currentInstr = 0;
        for (int32_t line = line0; line <= line1; ++line) {
            if (line >= b.numLines)
                break;
            NoteCell& note = b.note(line, track);
            if (note.instr)
                currentInstr = note.instr;
            visitNote(note);
            for (int32_t page = 0; page < b.numCmdPages; ++page) {
                visitCmd(b.cmd(page, line, track));
                visitCell(note, b.cmd(page, line, track));
            }
        }
    }
}

// 0x433930
void ScanTrack::scanTrack(Block& b, int32_t track)
{
    scanRange(b, track, 0, track, b.numLines - 1);
}

// 0x433950
void ScanBlock::scanBlock(Block& b)
{
    for (int32_t track = 0; track < b.numTracks; ++track)
        scanRange(b, track, 0, track, b.numLines - 1);
}

// 0x43F0C0
void ScanSubSong::scan(SubSong& ss)
{
    beginSubSong(ss);
    for (size_t i = 0; i < ss.blocks.size(); ++i) {
        Block& b = *ss.blocks[i];
        for (int32_t track = 0; track < b.numTracks; ++track)
            scanRange(b, track, 0, track, b.numLines - 1);
    }
}

// 0x43F150
void ScanSong::scan(Song& song)
{
    for (size_t i = 0; i < song.subSongs.size(); ++i)
        scan(*song.subSongs[i]);
}

} // namespace med
