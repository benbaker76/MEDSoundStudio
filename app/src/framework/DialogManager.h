// MED's DialogManager (g_app+552, ctor 0x452530): the open dialogs and
// their control tables (CtrlDesc.h). The list of open dialogs is the
// dialog layer's (ui::OpenDialogs, dialogs/Dialog.h); what MED did with the
// tables is here. Modality (beginModal / endModal), the dialogs' HWNDs and
// the tooltip window are the dialog layer's (see analysis/port/ui-framework.md).
//
// libmed's DialogManager::refreshControl / reinitControl / setSpinPos calls
// arrive through med::host() (MedHost -> ui::OnRefreshControl /
// OnSetSpinPos) and come here; a port can call these directly as well.
#pragma once

#include "framework/CtrlDesc.h"

#include <cstdint>

namespace ui {

class Dialog;

class DialogManager {
public:
    // 0x451B30 findControl: the next table entry with this control id over
    // the open dialogs from *iter on; its dialog in *dlg.
    static CtrlDesc* FindControl(int ctrlId, unsigned* iter, Dialog** dlg);
    // 0x451BA0 getDlgItem: the first open dialog that has the control in its table.
    static Dialog* GetDlgItem(int ctrlId);
    // 0x451BE0 findDialog.
    static Dialog* FindDialog(int dialogId);

    // 0x451E00: every open dialog showing the control shows its value again.
    static void RefreshControl(int ctrlId);
    // 0x451E80: every entry's init callback again.
    static void ReinitControl(int ctrlId);
    // 0x451EF0: RefreshControl but for one entry (the one being set).
    static void RefreshControlExcept(int ctrlId, const CtrlDesc* except);
    // 0x451F50: a 0-terminated list.
    static void RefreshControls(const int* ids);
    // 0x452010: UDM_SETPOS on the spin (type 8) with this id.
    static void SetSpinPos(int ctrlId, int pos);
    // 0x452640: enables / disables a dialog's table controls and IDOK / IDCANCEL.
    static void EnableDialogControls(int dialogId, bool enable);

    // 0x452080: a control was used (msg: WM_COMMAND 0x111 with its
    // notification code, 0x810A edit commit, 0x810B edit revert). True when
    // the table handled it.
    static bool HandleControlCommand(Dialog& d, uint32_t msg, int ctrlId, int code);
    // 0x4522D0: a scroll bar / track bar / spin moved to `pos` (SB_THUMBPOSITION).
    static bool HandleScroll(Dialog& d, int ctrlId, int pos);

    // MDialog::initControls (0x451C20) then the first refresh of every
    // entry (0x44F070, "subclassEditControls": 0x44EEB0 per entry), as
    // MDialog::staticDlgProc did before the dialog's WM_INITDIALOG.
    static void InitControls(Dialog& d);
    // 0x44EEB0: shows one entry's value.
    static void RefreshEntry(Dialog& d, CtrlDesc& c);
};

} // namespace ui
