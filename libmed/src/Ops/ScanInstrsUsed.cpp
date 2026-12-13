#include "med/ScanInstrsUsed.h"

#include "med/Song.h"

namespace med {

// 0x4397D0
void ScanInstrsUsed::visitNote(NoteCell& note)
{
    // MED wrote this[instr + 7], i.e. used[instr - 1] with no upper bound;
    // an instrument byte above 64 would land past the array.
    if (note.instr && note.instr <= used.size())
        used[note.instr - 1u] = true;
}

} // namespace med
