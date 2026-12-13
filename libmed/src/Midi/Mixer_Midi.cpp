// The Mixer's MIDI scheduling (0x47F200..0x47F280, classified midi): the
// events are stamped with the output time of the current position in the
// buffer being rendered.
#include "med/Mixer.h"

#include "med/EventScheduler.h"

namespace med {

// 0x47F200
void Mixer::scheduleMidi(int port, uint32_t shortMsg)
{
    if (!scheduler)
        return;
    scheduler->queueMidiShort(int32_t(bufferTimeBaseMs + 1000u * framesMixed / mixRate), port, shortMsg);
}

// 0x47F240: port -1, every port (MIDI clock F8 / FA / FC).
void Mixer::scheduleMidiAllPorts(uint32_t shortMsg)
{
    if (!scheduler)
        return;
    scheduler->queueMidiShort(int32_t(bufferTimeBaseMs + 1000u * framesMixed / mixRate), -1, shortMsg);
}

// 0x47F280: MED tested the port's low byte as a signed char.
void Mixer::scheduleMidiSysex(int port, const MidiDump* dump)
{
    if (int8_t(port) < 0 || !scheduler)
        return;
    scheduler->queueMidiLong(int32_t(bufferTimeBaseMs + 1000u * framesMixed / mixRate), port, dump);
}

} // namespace med
