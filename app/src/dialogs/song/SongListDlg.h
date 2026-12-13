// SongListDlg (vftable B5F1AC): "Songs In Current Module", MED's DIALOG
// 151 (modeless, sizable): the module's sub-songs (list 1333), new /
// delete, the selected one's name (1332).
#pragma once

#include "dialogs/song/SeqDlg.h"

namespace song {

class SongListDlg : public SeqDlg {
public:
    SongListDlg();   // 0x48E160

protected:
    void OnSelect(int index) override;                       // 0x48E1F0
    int GetItemValue(int index) override;                    // 0x48E210
    std::string GetItemText(int value, int index) override;  // 0x48FC80
    int GetCurrentIndex() override;                          // 0x48E220

private:
    std::vector<CtrlDesc> Table();   // 0xD55310 (returned by 0x48FD90 SeqDlg::getCommandTable_D55310)
    void RefreshList();              // 0x48E8B0
};

} // namespace song
