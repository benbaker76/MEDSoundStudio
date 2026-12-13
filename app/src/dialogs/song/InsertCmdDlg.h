// InsertCmdDlg (vftable B5CB84, 0x50 bytes): MED's DIALOG 161 "Insert
// Command into Song" (modeless; TrackerWin's command 0x9D46): a command
// picker (1389) starting with the command under the edit cursor, and
// Insert Command, which fills the range (or the cursor cell) with it.
#pragma once

#include "dialogs/song/CtrlDescDialog.h"

namespace song {

class InsertCmdDlg : public CtrlDescDialog {
public:
    // 0x44E4E0: +76 = the command at the cursor (current block, line, edit
    // track, command page) as cmd << 16 | arg1 << 8 | arg2.
    InsertCmdDlg();

    // 0x44E4D0 getDlgInfo (D50370) is the table below.
private:
    std::vector<CtrlDesc> Table();
    int value_ = 0;   // +76
};

} // namespace song
