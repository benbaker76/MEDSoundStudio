#include "dialogs/song/ExpandShrinkDlg.h"

#include <med/BlockEdit.h>
#include <med/Config.h>

namespace song {

// 0x457290
ExpandShrinkDlg::ExpandShrinkDlg() : CtrlDescDialog(177, Table())
{
    SetModal(false);
}

std::vector<CtrlDesc> ExpandShrinkDlg::Table()
{
    std::vector<CtrlDesc> t;
    t.push_back(CtrlDesc::Config(1473, CtrlSigned, 2800));
    t.push_back(CtrlDesc::Spin(1474));
    t.push_back(CtrlDesc::Button(1527, [] { med::edit_expandBlock(uint32_t(med::Config::getValue(2800))); }));   // 0x4572C0
    t.push_back(CtrlDesc::Button(1529, [] { med::edit_shrinkBlock(uint32_t(med::Config::getValue(2800))); }));   // 0x4572E0
    return t;
}

} // namespace song
