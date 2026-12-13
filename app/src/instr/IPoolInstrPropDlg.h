// IPoolInstrPropDlg: "Instrument Pool Entry Properties" (DIALOG 148,
// IPoolWin::onInstrProperties 0x469120), modeless. Its controls show the
// pool window's selected entry (IPoolWin+44) through the control table at
// 0xD534B0; a change goes back to the pool window as 0x8104 (update the
// item's columns, lParam the changed ones) or 0x8105 (rename).
#pragma once

#include "dialogs/Dialog.h"
#include "instr/CtrlTable.h"

namespace instr {

class IPoolInstrPropDlg : public ui::Dialog {
public:
    // 0x468A70: MDialog(148, parent, modeless)
    IPoolInstrPropDlg();
    // 0x4691A0 (scalar deleting destructor): the MDialog's.

    // 0x4697C0 (symbols: InstrListWin::getClassInfo; it returns 0xD534B0,
    // this dialog's control table, so it is this dialog's getControlTable).
    CtrlTable& InstrControlTable() { return table_; }
    // DialogManager::refreshControls(g_ipoolHelpFields) (0xD53488): the
    // controls again, for IPoolWin::updateSelection.
    static void RefreshFields();

protected:
    void OnInit() override;
    void OnCommand(int id, int code) override;
    void OnScroll(int id, int pos) override;

private:
    CtrlTable table_;
};

} // namespace instr
