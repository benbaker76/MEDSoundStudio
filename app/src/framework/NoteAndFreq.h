// NoteAndFreqClass (NoteAndFreq::wndProc 0x495750): a NoteButton (the left
// 40 %) and a numeric edit (60 %) with the frequency in Hz. A note set on
// the button sets the frequency from the player's note table (finetune of
// the current instrument; 0 for no note); a frequency typed in the edit
// (Enter / Tab / focus lost: MED's edit subclass 0x810A) sets the note
// nearest to it (Mixer::freqToNote), clamped to 65535; Esc (0x810B) puts
// the frequency back. Either way the dialog gets WM_COMMAND(id)
// (OnCommand(id, 0)). Used by the instrument parameters (114: 1218) and
// the pitch change dialog (131: 1160, 1161).
//
// Messages: 0x500 set note, 0x501 get note (to the NoteButton), 0x502 set
// frequency (lParam; the note follows), 0x503 get frequency (*(uint32_t*)lParam).
#pragma once

#include "dialogs/CustomControls.h"
#include "framework/EditSubclass.h"
#include "framework/NoteButton.h"

#include <cstdint>

namespace framework {

class NoteAndFreq : public ui::CustomControl {
public:
    static constexpr uint32_t SetNoteMsg = 0x500, GetNoteMsg = 0x501, SetFreqMsg = 0x502, GetFreqMsg = 0x503;

    NoteAndFreq();

    void SetNote(uint8_t note) { button_.SetNote(note); }   // 0x500
    uint8_t Note() const { return button_.Note(); }         // 0x501
    void SetFreq(uint32_t freq);                            // 0x502
    uint32_t Freq() const { return freq_; }                 // 0x503

    intptr_t Message(uint32_t msg, uintptr_t wParam, intptr_t lParam) override;
    void Paint(editor::Canvas& c) override;
    bool KeyDown(const editor::Key& k) override;
    void MouseEvent(const editor::Mouse& m) override;
    void Focus(bool gained) override;
    void SetEnabled(bool on) override;

private:
    void noteChanged();               // WM_COMMAND from the NoteButton (id 0)
    void editMessage(uint32_t msg);   // 0x810A / 0x810B from the edit
    void showFreq();                  // SetDlgItemInt(1, freq) under the +16 guard
    float split() const { return float(int(4 * Width()) / 10); }

    NoteButton button_;     // +0
    EditSubclass edit_;     // +4 (control id 1)
    uint32_t freq_ = 0;     // +12
    int updating_ = 0;      // +16
    bool editFocus_ = true; // which of the two has the keyboard focus
};

} // namespace framework
