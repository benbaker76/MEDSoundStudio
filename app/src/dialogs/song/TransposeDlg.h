// TransposeDlg (vftable B5C4A8): MED's DIALOG 153 "Transpose" (modeless):
// octave / halfstep up and down of the notes in the scope of its
// RangeOpArea (1335); out-of-range notes per MED.cfg 2400 (1340).
#pragma once

#include "dialogs/song/CtrlDescDialog.h"

namespace song {

class TransposeDlg : public CtrlDescDialog {
public:
    TransposeDlg();   // 0x443770 (also registered the RangeOpArea class: ui-framework's)

private:
    std::vector<CtrlDesc> Table();   // 0xD4FF18
};

} // namespace song
