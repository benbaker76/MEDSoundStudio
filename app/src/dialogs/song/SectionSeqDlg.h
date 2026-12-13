// SectionSeqDlg (vftable B5F10C): the Section Sequence window, MED's
// DIALOG 122 (modeless, sizable): the sub-song's sections, each the index
// of a playing sequence (list 1106, the playing sequence of the selection
// in 1107).
#pragma once

#include "dialogs/song/SeqDlg.h"

namespace song {

class SectionSeqDlg : public SeqDlg {
public:
    SectionSeqDlg();   // 0x48D920

    // 0x48DA90 SectionSeqDlg::refresh: the marker and 1105 / 1107.
    static void Refresh();

protected:
    void OnSelect(int index) override;                       // 0x48D9A0
    int GetItemValue(int index) override;                    // 0x48F740
    std::string GetItemText(int value, int index) override;  // 0x48F780
    int GetCurrentIndex() override;                          // 0x48DA50

private:
    std::vector<CtrlDesc> Table();   // 0xD54FA0 (returned by 0x48F930, symbols.json's BlockListDlg::getCommandTable)
    void RefreshList();              // 0x48E680
};

} // namespace song
