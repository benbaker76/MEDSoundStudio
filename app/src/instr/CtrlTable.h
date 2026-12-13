// MED's control descriptor tables (CtrlDesc, 40 bytes each, ending with id
// 0): the dialogs of ui.instr have no dialog procedure of their own. MDialog
// returns the table from a virtual (InstrParamDlg 0x456760 -> 0xD51380,
// IPoolInstrPropDlg -> 0xD534B0) and DialogManager (ui.framework) does the
// rest: initControls 0x451C20, refreshControl 0x451E00 (loc_44EEB0 per
// entry), handleControlCommand 0x452080 and handleScroll 0x4522D0. A
// descriptor: id +0, type +4 (bit 31 set while its setter runs), the value
// getter +8 (also says whether the control is enabled), the control writer
// +12, the value setter +16, the control reader +20, min +24 / max +28, a
// setting id +32, an init callback +36 (fills combo boxes).
//
// Here the getter and setter are lambdas (MED's were small functions next
// to the dialog's, ported where the tables are built); the writers and
// readers are the types' (setWindowTextSigned 0x44F0E0, ..., comboSetCurSel
// 0x44F640). ui::Dialog has no table mechanism, so this does the
// DialogManager's part for these two dialogs.
#pragma once

#include <functional>
#include <string>
#include <vector>

namespace ui {
class Dialog;
}

namespace instr {

enum class CtrlType : int {
    NoteFreq = 0,   // NoteAndFreqClass (messages 0x502 set / 0x503 get the frequency)
    Check = 1,      // check box
    Signed = 2,     // edit, "%d"
    Text = 3,       // edit, a string
    Button = 4,     // push button: the setter runs on BN_CLICKED
    Unsigned = 5,   // edit, "%u"
    Hex = 6,        // edit, "%02lX"
    ScrollBar = 7,
    Spin = 8,       // up-down: its range and value are the entry before it (its buddy)
    Radio = 9,      // first radio button of a group: the value is the checked one's index
    RadioNext = 10, // the group's other buttons
    Combo = 11,     // combo box: the value is the selection
    MidiBank = 16,  // edit, a MIDI bank: "n" up to 127, else "msb/lsb"
};

struct CtrlDesc {
    CtrlDesc() = default;
    CtrlDesc(int i, CtrlType t) : id(i), type(t) {}

    int id = 0;
    CtrlType type = CtrlType::Text;
    // +8: the value; sets `enabled` (false: the control is disabled).
    std::function<int(bool& enabled)> get;
    // +8 for Text controls.
    std::function<std::string(bool& enabled)> getText;
    // +16
    std::function<void(int value)> set;
    std::function<void(const std::string& text)> setText;
    int min = 0, max = 0;   // +24 / +28: both 0, no clamping
    // +36: initialises the control (WM_INITDIALOG and reinitControl).
    std::function<void(ui::Dialog& dlg, int id)> init;
    // A refresh of this entry updates these controls too (the edit's
    // up-down, whose position shows the value in the port's dialogs).
    int spin = 0;
};

class CtrlTable {
public:
    explicit CtrlTable(std::vector<CtrlDesc> entries) : entries_(std::move(entries)) {}

    // MDialog::initControls (0x451C20): up-down ranges from their buddy,
    // scroll bar ranges, then each entry's init callback.
    void InitControls(ui::Dialog& dlg);
    // DialogManager::refreshControl (0x451E00) for one id (all entries with
    // it; nothing when the dialog has none).
    void RefreshControl(ui::Dialog& dlg, int id);
    // DialogManager::reinitControl (0x451E80): the init callback again.
    void ReinitControl(ui::Dialog& dlg, int id);
    // Every entry, in table order.
    void RefreshAll(ui::Dialog& dlg);
    // DialogManager::handleControlCommand (0x452080): BN_CLICKED and
    // CBN_SELCHANGE, and the edits' commit (MED's 0x810A, the port's
    // EN_KILLFOCUS). True when the id is the table's.
    bool HandleCommand(ui::Dialog& dlg, int id, int code);
    // DialogManager::handleScroll (0x4522D0) with SB_THUMBPOSITION: the
    // port's up-downs and track bars report their new position.
    bool HandleScroll(ui::Dialog& dlg, int id, int pos);

    const CtrlDesc* Find(int id) const;

private:
    void refreshEntry(ui::Dialog& dlg, const CtrlDesc& d);
    int entryIndex(int id) const;

    std::vector<CtrlDesc> entries_;
    int inSetter_ = 0;   // the type's bit 31: the entry whose setter runs is not refreshed
};

} // namespace instr
