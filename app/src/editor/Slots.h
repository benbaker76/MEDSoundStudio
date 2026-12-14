// The GL slots (app/ui/glarea.slint): which GlArea a GlWidget draws into.
// Each part of the program numbers its areas inside its own range, so the
// ports never collide; a dialog's custom control is
// generated::CustomSlot(dialog id, model index) (>= 0x10000).
#pragma once

namespace editor::slot {

constexpr int Tracker = 1;            // TrackerWin's track data; 2..0xFF: its other parts
constexpr int TrackerEnd = 0xFF;
constexpr int SampleEditor = 0x100;   // SampleEdWin: 0x100 the waveform; up to 0x1FF
constexpr int SynthEditor = 0x200;    // SynthEdDlg's own areas besides its dialog's custom controls
constexpr int MidiMessages = 0x300;   // MIDIMsgEdDlg / HexEdit_Int
constexpr int InstrumentList = 0x400; // InstrListWin
constexpr int InstrumentPool = 0x500; // IPoolWin
constexpr int TrackProperties = 0x600;// TrackPropsWin
constexpr int Vst = 0x700;            // ui.vst
constexpr int Main = 0x800;           // OctaMEDWin's own (ui.main)
constexpr int Framework = 0x900;      // ui.framework (NoteButton ...)
constexpr int HighLife = 0xA00;       // HighlifeEditWindow (HighLife's own editor)
constexpr int RangeEnd = 0xFFFF;

} // namespace editor::slot
