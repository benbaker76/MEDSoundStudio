// PlaySeqDlg (vftable B5F084): the Playing Sequence window, MED's DIALOG
// 120 (modeless, sizable): the sub-song's playing sequences (spin 1084,
// insert / append / delete, name 1088) and the entries of the current one
// (list 1082: blocks, STOP and POSJUMP commands).
#pragma once

#include "dialogs/song/SeqDlg.h"

namespace song {

class PlaySeqDlg : public SeqDlg {
public:
    PlaySeqDlg();   // 0x48D300

    // 0x48D3F0 PlaySeqDlg::refresh: the open dialog's marker (0x501) and
    // controls 1095 / 1096 / 1345 / 1346.
    static void Refresh();
    // 0x48D380
    static void UpdateCommandStates();
    // 0x48D670 / 0x48D730: an entry {current block, 0} inserted at the
    // list's selection / appended.
    static void InsertEntry();
    static void AppendEntry();

protected:
    void OnSelect(int index) override;                       // 0x48E9D0 onSelectEntry
    int GetItemValue(int index) override;                    // 0x48EAF0
    std::string GetItemText(int value, int index) override;  // 0x48EB70
    void AfterSelChange() override { UpdateCommandStates(); }
    int GetCurrentIndex() override;                          // 0x48D3B0

private:
    std::vector<CtrlDesc> Table();   // 0xD54BC8 (getCommandTable 0x48F3A0)
    void RefreshList();              // 0x48EF60
};

} // namespace song
