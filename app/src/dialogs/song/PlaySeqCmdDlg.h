// PlaySeqCmdDlg (vftable B5F0D0, 0x4C bytes): MED's DIALOG 154 "Playing
// Sequence Cmd", the command of the entry selected in the Playing Sequence
// window: none (a block), STOP or POSJUMP with the position (1346).
#pragma once

#include "dialogs/song/CtrlDescDialog.h"

namespace song {

class PlaySeqCmdDlg : public CtrlDescDialog {
public:
    PlaySeqCmdDlg();

    // 0x48E350 PlaySeqCmdDlg::run: shown when the Playing Sequence window is open.
    static void Run();
    // 0x48E3F0 PlaySeqDlg::insertCommand: an entry inserted at the
    // selection, selected, then this dialog.
    static void InsertCommand();
    // 0x48E480: an entry appended, the last item selected, then this dialog.
    static void AppendCommand();
    // 0x48F3B0 PlaySeqDlg::updatePlaySeqSpinRange (loc_451F80 on 1346): the
    // range of the position for combo index `sel` (1 POSJUMP: 1..entries).
    static void UpdatePlaySeqSpinRange(int sel);

private:
    std::vector<CtrlDesc> Table();   // 0xD54F00 (returned by 0x48F730, symbols.json's SectionSeqDlg::getCommandTable)
};

} // namespace song
