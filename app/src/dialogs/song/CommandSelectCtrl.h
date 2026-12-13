// CommandSelectCtrl: MED's OctaCommandSelectClass (wndProc 0x44C8A0,
// registered by 0x44CDB0), the command picker of the Insert Command (161)
// and Generate Slide (162) dialogs: a combo box of g_cmdTable's 44 entries
// (only without style bit 0: the slide's end picker has none) and below it
// two labelled number fields with up-downs for the command's arguments,
// laid out per the entry (CmdTable_decodeParams).
//
// Messages (MED's ids, also through Message()): 0x500 the packed command
// into *lParam, 0x501 set from a packed command, 0x502 the entry index into
// *lParam, 0x503 select entry lParam with zero arguments. A change sends
// WM_COMMAND to the dialog (NotifyParent).
//
// Drawn with GL: the combo box opens MED's list as a popup menu; a field
// takes digits, '-', Backspace, the arrow keys and the wheel; its right end
// is the up-down.
#pragma once

#include "dialogs/CustomControls.h"

#include <string>

namespace song {

class CommandSelectCtrl : public ui::CustomControl {
public:
    // WM_CREATE: style bit 0 set = no combo box. The template's styles are
    // not passed to custom controls; the owner says so (SetHasCombo).
    CommandSelectCtrl() = default;
    void Created() override;
    void SetHasCombo(bool on) { hasCombo_ = on; Invalidate(); }

    // 0x44C790 CommandSelectCtrl::selectCommand
    void SelectCommand(int index, int valA, int valB);
    int Index() const { return index_; }
    // 0x500: CmdTable_encodeParams(field 2, field 3, index)
    int Packed() const;
    // 0x501: findIndex, decodeParams, selectCommand, then WM_COMMAND to the dialog.
    void SetPacked(int packed, bool notify = true);

    intptr_t Message(uint32_t msg, uintptr_t wParam, intptr_t lParam) override;
    void Paint(editor::Canvas& c) override;
    void MouseEvent(const editor::Mouse& m) override;
    bool Wheel(float dx, float dy, const editor::Mouse& at) override;
    bool KeyDown(const editor::Key& k) override;
    void Focus(bool gained) override;

    // 0x44CDB0 CommandSelectCtrl::registerClass (the table itself is libmed's g_cmdTable).
    static void RegisterClass();

private:
    struct Field {
        int value = 0;
        int min = 0, max = 0;
        bool enabled = false;
        std::string label;
        std::string typed;   // digits being typed (focus)
    };
    float lineHeight() const;
    void fieldRect(int f, float& x, float& y, float& w, float& h) const;
    void step(int f, int delta);
    void changed();   // EN_CHANGE: WM_COMMAND (code 0) to the dialog
    void commitTyped();

    bool hasCombo_ = true;
    int index_ = 0;    // +28
    Field fields_[2];  // edits 2 / 3 with their up-downs
    int focus_ = -1;   // the field taking keys
};

} // namespace song
