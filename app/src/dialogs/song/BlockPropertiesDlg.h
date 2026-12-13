// BlockPropertiesDlg (vftable B5D54C): MED's DIALOG 118 "Block
// Properties" (modeless): the current block's name, tracks, lines and
// command pages.
#pragma once

#include "dialogs/song/CtrlDescDialog.h"

namespace song {

class BlockPropertiesDlg : public CtrlDescDialog {
public:
    BlockPropertiesDlg();   // 0x454EF0

private:
    std::vector<CtrlDesc> Table();   // 0xD51240
};

} // namespace song
