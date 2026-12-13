// SongPropertiesDlg (vftable B5D514): MED's DIALOG 117 "Song Properties"
// (modeless): the current sub-song's name, player flags, play transpose,
// channels and volumes.
#pragma once

#include "dialogs/song/CtrlDescDialog.h"

namespace song {

class SongPropertiesDlg : public CtrlDescDialog {
public:
    SongPropertiesDlg();   // 0x454BB0

private:
    static std::vector<CtrlDesc> Table();   // 0xD50FE8
};

} // namespace song
