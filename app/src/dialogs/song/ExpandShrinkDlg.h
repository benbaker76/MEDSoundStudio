// ExpandShrinkDlg (vftable B5DAB8): MED's DIALOG 177 "Expand/Shrink Block"
// (modeless): the factor (MED.cfg 2800), expand / shrink the current block.
#pragma once

#include "dialogs/song/CtrlDescDialog.h"

namespace song {

class ExpandShrinkDlg : public CtrlDescDialog {
public:
    ExpandShrinkDlg();   // 0x457290

private:
    static std::vector<CtrlDesc> Table();   // 0xD522F8 (getControlTable 0x457300)
};

} // namespace song
