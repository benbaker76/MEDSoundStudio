// AnnoDlg (vftable B5D438, 0x58 bytes): MED's DIALOG 115 "Module
// Annotation" (modeless, sizable): the song's name ("Short Text", 1036)
// and annotation ("Long Text", 1038).
#pragma once

#include "dialogs/song/CtrlDescDialog.h"

namespace song {

class AnnoDlg : public CtrlDescDialog {
public:
    AnnoDlg();   // 0x4534C0

protected:
    // 0x4534F0 AnnoDlg::onInitDialog: MED measured the margins of 1036 /
    // 1038 for onSize (0x4535A0) and gave 1038 the fixed font
    // (GetStockObject(ANSI_FIXED_FONT)); the dialog is not sizable here.
    void OnInit() override;

private:
    static std::vector<CtrlDesc> Table();   // 0xD50BA0
};

} // namespace song
