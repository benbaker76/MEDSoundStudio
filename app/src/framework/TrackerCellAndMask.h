// TrackerCellAndMaskClass (0x4446D0): one tracker cell, "C-4 01020304"
// (note, instrument, command, two argument bytes: "%s %2X%02X%04X"), any
// part of which can be a wildcard ('x'): the find / replace dialog (155:
// 1352 find, 1353 replace) and the programmable keys (163: 1394).
//
// Editing as MED did: hold the left button down on the cell and type; the
// column under the pointer takes the key. On the note (columns 0..2) a
// piano key sets the note, Del clears it, Enter makes it a wildcard; on a
// hex digit (4..11) 0-9 / A-F set the digit (the instrument's first digit
// only 0..3), Enter makes it a wildcard. Every key the cell takes notifies
// the dialog (WM_COMMAND(id): OnCommand(id, 0)).
//
// Messages: 0x500 set cell (wParam: uint16_t* note | instr << 8, lParam:
// uint32_t* command | arg1 << 8 | arg2 << 16 | byte 5 << 24), 0x501 get
// cell (the same pointers), 0x502 set mask (lParam), 0x503 get mask
// (*(uint16_t*)lParam), 0x504 disable (lParam != 0: shows "Selection").
// Mask bits: 0x100 note, 0x80 >> n the hex digit n (0 = instrument high).
#pragma once

#include "dialogs/CustomControls.h"

#include <array>
#include <cstdint>

namespace framework {

class TrackerCellAndMask : public ui::CustomControl {
public:
    static constexpr uint32_t SetCellMsg = 0x500, GetCellMsg = 0x501, SetMaskMsg = 0x502, GetMaskMsg = 0x503,
                              DisableMsg = 0x504;
    static constexpr uint16_t NoteMask = 0x100;

    // The cell's 6 bytes as MED kept them (+0 note, +1 instrument, +2
    // command, +3 / +4 the argument bytes, +5).
    using Cell = std::array<uint8_t, 6>;
    void SetCell(const Cell& cell);   // 0x500
    const Cell& GetCell() const { return cell_; }   // 0x501
    void SetMask(uint16_t mask);      // 0x502
    uint16_t Mask() const { return mask_; }   // 0x503
    void SetDisabled(bool on);        // 0x504

    intptr_t Message(uint32_t msg, uintptr_t wParam, intptr_t lParam) override;
    void Paint(editor::Canvas& c) override;
    bool KeyDown(const editor::Key& k) override;
    void MouseEvent(const editor::Mouse& m) override;
    void Focus(bool gained) override;

private:
    float textX(const editor::Canvas* c) const;
    Cell cell_{};             // +0..+5
    uint16_t mask_ = 0;       // +32
    bool pressed_ = false;    // +34 (the button held: SetCapture)
    bool disabled_ = false;   // +35
    float mouseX_ = -1, mouseY_ = -1;   // GetCursorPos / ScreenToClient
    float cellW_ = 7;         // g_app+23800: the font's character width
};

} // namespace framework
