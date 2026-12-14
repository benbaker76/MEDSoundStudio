// A VST instrument hosted inside HighLife (CHighLife::host_*, MED's
// CHighLife+976772 host_plug / +976776 host_plug_can_process): libmed's
// own HighLifeVstHost.cpp, on top of med::VSTPlugin. What the adapter
// (Core/HighLifeInstrument.cpp) asks of it.
#pragma once

#include <cstdint>

#include "windows.h"

class CHighLife;

namespace med::hlhost {

// A plugin is hosted and may play (live: notes go to it, its output into
// the mix, Mixer::fillBuffer).
bool Active(CHighLife* h);
// A MIDI short message to the hosted plugin (MED's noteOn queued 0x90 key vel).
void SendMidi(CHighLife* h, uint8_t status, uint8_t data1, uint8_t data2);
// The freezer (Generate: the plugin sampled into zones) runs one zone per
// editor tick; true while it does (the editor takes no input).
bool Freezing(CHighLife* h);
void Step(CHighLife* h, HWND editor);
// Stops a freeze half way (the editor closed), as if it had ended there.
void StopFreeze(CHighLife* h);
// The instance goes: the plugin unloaded.
void Release(CHighLife* h);

} // namespace med::hlhost
