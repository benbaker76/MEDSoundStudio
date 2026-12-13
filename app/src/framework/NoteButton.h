// NoteButtonClass (NoteButton::wndProc 0x493C30): a push button showing a
// note name. While the button is held down a key of the computer keyboard
// as a piano sets the note (keyToNote), Del clears it; the dialog gets
// WM_COMMAND(id) (OnCommand(id, 0)). Keys while the button is up go to the
// dialog. Used by the chord dialog (137) and inside NoteAndFreqClass.
//
// Messages: 0x500 set note (lParam), 0x501 get note (*(uint8_t*)lParam).
#pragma once

#include "dialogs/CustomControls.h"

#include <cstdint>
#include <functional>

namespace framework {

class NoteButton : public ui::CustomControl {
public:
    static constexpr uint32_t SetNoteMsg = 0x500, GetNoteMsg = 0x501;

    // 0x500: the note and the button's text (noteName).
    void SetNote(uint8_t note);
    // 0x501.
    uint8_t Note() const { return note_; }

    intptr_t Message(uint32_t msg, uintptr_t wParam, intptr_t lParam) override;
    void Paint(editor::Canvas& c) override;
    bool KeyDown(const editor::Key& k) override;
    void MouseEvent(const editor::Mouse& m) override;
    void Focus(bool gained) override;

    // NoteAndFreq draws its NoteButton in a part of its own area and hears
    // of a change through `changed` (MED: WM_COMMAND to the parent window).
    void PaintIn(editor::Canvas& c, float x, float y, float w, float h);
    bool Pressed() const { return pressed_; }
    void SetPressed(bool on);
    std::function<void()> changed;

private:
    void notify();
    uint8_t note_ = 0;      // +0
    bool pressed_ = false;  // the inner button's BST_PUSHED
};

} // namespace framework
