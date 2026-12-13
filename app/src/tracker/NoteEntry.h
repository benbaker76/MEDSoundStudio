// The tracker's free functions of ui.tracker: the computer keyboard as a
// piano (keyToNote, g_keyToNoteTable 0xD53DD0), note preview, the edit
// step (spacing), note names, the player's period table lookup MED's
// symbols call KeyMap::lookup, and the modifier state MED read with
// GetKeyState.
#pragma once

#include "editor/GlWidget.h"

#include <cstdint>
#include <string>

namespace med {
class Player;
}

namespace tracker {

// GetKeyState(VK_SHIFT / VK_CONTROL / VK_MENU / VK_LCONTROL) < 0: the
// modifiers held now (SDL's state; the ports of MED's handlers read it
// where MED called GetKeyState).
bool ShiftDown();
bool ControlDown();
bool AltDown();
bool LeftControlDown();

// The PC scan code (set 1) of a key, as WM_KEYDOWN's lParam bits 16..23
// carried it: Slint reports the character, so this assumes the US layout
// MED's table was laid out on (row Z..M is the lower octave, Q..I the
// upper). 0 when the key has none.
int ScanCode(const editor::Key& k);

// 0x46F6F0: the note of a key by its scan code: g_keyToNoteTable + 12 *
// keyboard octave (config 1700) + 1, 0 when none or >= 128. Shift + 1 / 2 /
// 4 / S give 0x82 / 0x83 / 0x84 / 0x80 (11k, 22k, 44k, STP); F (scan 33)
// gives 0x81 (DEF), or with Shift the current instrument's default note
// (Instrument::checkFreq).
int8_t keyToNote(int scanKey);

// 0x4704F0: plays `note` of instrument `instr` (0-based) on `track` when
// the instrument has something to play; with "Polyphonic Play" (1711) and
// not in edit mode (1701) round-robin over the block's tracks while the
// player is idle. 0x80 (STP) plays nothing.
void previewNote(uint8_t note, unsigned instr, int track);

// 0x4AB750: the lines to advance after an entry from `line`: 1 without
// Spacing (1702); else up to Spacing Value (1708) lines, stopping at a
// multiple of it with Auto-Round (1710).
int editStepLines(int line);
// 0x4AB7B0 (not in symbols.json; OctaMEDWin::onKeyDown's Up arrow calls
// it): the same, counting backwards.
int editStepLinesBack(int line);

// 0x4AACD0: g_noteNames (0xD59B10) for 0..0x84, else "???". 0 is MED's
// three middle dots (Latin-1 0xB7).
std::string noteName(uint8_t note);

// 0x433810 KeyMap::lookup (symbols.json's name; it reads the player's
// period table at Player+9404, Mixer::noteFreq's row 8 + set): entry `key`
// of row `set`, keys above 71 read entry 71.
uint16_t KeyMapLookup(const med::Player& player, uint8_t key, int set);

// 0x4341F0 SelState::reset: zeroes the two words and refreshes controls
// 1413, 1417 and 1421.
struct SelState {
    int32_t a = 0;   // +0
    int32_t b = 0;   // +4
    void reset();
};

} // namespace tracker
