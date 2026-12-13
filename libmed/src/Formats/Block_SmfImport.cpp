// Block::markAllEmpty (io.formats, the SMF importer's "free cell" mark).
#include "med/Song.h"

namespace med {

// 0x4A1F00 (symbols: Block::fillEmptyMarker)
void Block::markAllEmpty()
{
    for (int track = 0; track < numTracks; ++track)
        for (int line = 0; line < numLines; ++line)
            notes[size_t(track + line * numTracks)].note = 0x81;
}

} // namespace med
