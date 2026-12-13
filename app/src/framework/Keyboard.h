// What MED's own controls (NoteButton, TrackerCellAndMask) share with the
// tracker: note names and the computer keyboard as a piano.
//
// noteName (0x4AACD0) and keyToNote (0x46F6F0) are ui.tracker's; these are
// the framework's copies for its controls, the same tables and arithmetic.
// TODO(integration): one copy once ui-tracker's port of them is in.
#pragma once

#include "editor/GlWidget.h"

#include <cstdint>
#include <string>

namespace framework {

// noteName (0x4AACD0): g_noteNames (0xD59B10): 0 "···", 1..127 C-~ .. F#9
// ('~' octave -1), 0x80..0x84 STP DEF 11k 22k 44k, past that "???".
std::string NoteName(uint8_t note);
// Draws a note name as MED's font did: the middle dots of note 0 as dots
// (the MSDF face has no U+00B7).
void DrawNoteText(editor::Canvas& c, const std::string& text, float x, float y, uint32_t rgb, float em);

// keyToNote (0x46F6F0): the note of a key by its scan code (WM_KEYDOWN's
// lParam bits 16..23), MED's byte_D53DD0 table + 12 * the keyboard octave
// (cfg 1700) + 1; 0 for none. With Shift: '1' (2) 0x82, '2' (3) 0x83, '4'
// (5) 0x84, 'A' (30) 0x80; 'F' (33) is 0x81 without Shift and the current
// instrument's default pitch note with it (both only while a song exists).
uint8_t KeyToNote(int scanKey, bool shift);

} // namespace framework
