#include "med/ScanMapInstruments.h"

#include "med/Song.h"

namespace med {

// 0x439810
void ScanMapInstruments::visitNote(NoteCell& note)
{
    if (note.instr)
        note.instr = uint8_t(uint8_t(map[note.instr - 1]) + 1);
}

} // namespace med
