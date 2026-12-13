// The MIDI device combo boxes MED's dialogs filled (their init callbacks).
#pragma once

namespace ui {
class Dialog;
}

namespace settings {

// 0x456D20 fillMidiOutCombo: "Unassigned" (string 652), then the MIDI out
// devices (MidiOut::deviceNames). (MidiDevMapDlg.cpp)
void fillMidiOutCombo(ui::Dialog& d, int id);
// 0x471F10: the 256 MIDI out ports by their device's name
// (MidiOut::getPortDeviceName). (MIDISettingsDlg.cpp)
void fillMidiPortCombo(ui::Dialog& d, int id);
// 0x471F50: the MIDI in devices. (MIDISettingsDlg.cpp)
void fillMidiInCombo(ui::Dialog& d, int id);

} // namespace settings
