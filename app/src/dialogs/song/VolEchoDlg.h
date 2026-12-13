// VolEchoDlg (vftable B5C518): MED's DIALOG 160 "Volume Echo" (modeless):
// distance and minimum volume (MED.cfg 2600 / 2601) and Generate Echo.
#pragma once

#include "dialogs/song/CtrlDescDialog.h"

namespace song {

class VolEchoDlg : public CtrlDescDialog {
public:
    VolEchoDlg();   // 0x443BD0

private:
    static std::vector<CtrlDesc> Table();   // 0xD50210
};

} // namespace song
