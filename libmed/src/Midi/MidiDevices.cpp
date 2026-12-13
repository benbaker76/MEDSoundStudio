// The program's MIDI device factory (med/MidiDevices.h).
#include "med/MidiDevices.h"

namespace med {

namespace {
MidiDevices* g_midiDevices = nullptr;
} // namespace

MidiDevices* midiDevices()
{
    return g_midiDevices;
}

void setMidiDevices(MidiDevices* devices)
{
    g_midiDevices = devices;
}

} // namespace med
