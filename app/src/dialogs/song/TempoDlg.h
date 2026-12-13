// TempoDlg (vftable B5D994): MED's DIALOG 141 "Song Tempo" (modeless):
// the current sub-song's tempo, ticks per line, lines per beat and mode.
#pragma once

#include "dialogs/song/CtrlDescDialog.h"

namespace song {

class TempoDlg : public CtrlDescDialog {
public:
    TempoDlg();   // 0x456AD0

private:
    static std::vector<CtrlDesc> Table();   // 0xD52590 (symbols.json's getControlTable 0x456AC0 returns 0xD51EA8, dialog 119's)
};

} // namespace song
