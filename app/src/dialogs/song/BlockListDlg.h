// BlockListDlg (vftable B5F15C): the Block List window, MED's DIALOG 123
// (modeless, sizable): the sub-song's blocks (list 1119), new / delete,
// the selected block's name (1120), and adding it to the playing sequence.
#pragma once

#include "dialogs/song/SeqDlg.h"

namespace song {

class BlockListDlg : public SeqDlg {
public:
    BlockListDlg();   // 0x48DCE0

    // 0x48DE60 BlockListDlg::refresh: the marker and 1118 / 1120.
    static void Refresh();

protected:
    void OnSelect(int index) override;                       // 0x48DD60
    int GetItemValue(int index) override;                    // 0x48DE10
    std::string GetItemText(int value, int index) override;  // 0x48F940
    int GetCurrentIndex() override;                          // 0x48DE20

private:
    std::vector<CtrlDesc> Table();   // 0xD55158 (returned by 0x48FC70, symbols.json's SongListDlg::getCommandTable)
    void RefreshList();              // 0x48E7D0
};

} // namespace song
