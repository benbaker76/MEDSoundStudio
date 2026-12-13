// FindReplaceDlg (vftable B5C4E0): MED's DIALOG 155 "Find & Replace"
// (modeless): the find and replace cells (TrackerCellAndMaskClass 1353 /
// 1352, EditOps' patterns and masks), find previous / next, and replace
// all in the scope of its FireRangeOpArea (1359).
#pragma once

#include "dialogs/song/CtrlDescDialog.h"

namespace song {

class FindReplaceDlg : public CtrlDescDialog {
public:
    FindReplaceDlg();   // 0x443B50 (also registered FireRangeOpArea / TrackerCellAndMaskClass: ui-framework's)

private:
    std::vector<CtrlDesc> Table();   // 0xD50030
    // 0x443A10 / 0x443A60 / 0x443AB0 / 0x443B00
    void LoadFindPattern();
    void SaveFindPattern();
    void LoadReplacePattern();
    void SaveReplacePattern();
};

} // namespace song
