// The docked panels (app/ui/panels/*.slint): MED's top-level windows other
// than the main one. Show / hide stand for MED creating and destroying the
// window (cmd_openSampleEditor 0x448450, cmd_instrumentPool 0x4486B0 ...);
// a panel's port hears of it through OnShown, and its GL slots are blanked
// when it closes (their group is the panel's name).
//
// Each panel's command toggles it until its port registers its own handler
// (which then calls Show and does what MED did after creating the window).
#pragma once

#include <functional>

namespace panels {

enum class Id { InstrumentList, InstrumentPool, SampleEditor, TrackProperties, MidiMessages };

void Show(Id p, bool shown);
bool Shown(Id p);
void Toggle(Id p);
// The panel's name in the Panels global, and its GL slots' group.
const char* Name(Id p);
// Called after the panel opens (true) or closes (false), from Show or its close box.
void OnShown(Id p, std::function<void(bool shown)> fn);

} // namespace panels
