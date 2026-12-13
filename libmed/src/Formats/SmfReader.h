// Standard MIDI File event parsing for the importer (0x4A1F70, 0x4A2070).
#pragma once

#include <cstdint>

namespace med {

class SmfReader {
public:
    // 0x4A1F70: reads the variable-length delta into *delta and one event
    // with running status (*runningStatus updated when a status byte is
    // present); *data points at the event's data bytes; *cursor advances
    // past the event. SysEx F0 / F7 (length byte + payload) and meta FF
    // (type, length byte, payload) are skipped: MED reads their length as
    // one byte, not a variable-length quantity (a quirk to keep). Returns
    // the status byte (MED: eax, a byproduct; callers ignore it).
    static int readEvent(const uint8_t** cursor, uint8_t* runningStatus, int32_t* delta, const uint8_t** data);

    // 0x4A2070: from `cursor` (status as running status) scans to the
    // note-off of `note` on the same channel (8x, or 9x with velocity 0)
    // and returns the ticks summed up to it; 0 if `end` is reached first.
    static int findNoteOff(const uint8_t* cursor, uint8_t status, uint8_t note, const uint8_t* end);
};

} // namespace med
