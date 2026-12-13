#include "dialogs/song/TransposeDlg.h"

#include "dialogs/song/SongHelpers.h"
#include "LangStrings.h"

#include <med/BlockEdit.h>

namespace song {

// 0x443770
TransposeDlg::TransposeDlg() : CtrlDescDialog(153, {})
{
    SetModal(false);
    table_ = Table();
}

std::vector<CtrlDesc> TransposeDlg::Table()
{
    std::vector<CtrlDesc> t;
    CtrlDesc d;
    // 1335 the scope: getter 0x443700 (0), writer 0x444540 (0x501), reader 0x444560 (0x502)
    d.id = med::RangeOpTransposeCtrl;
    d.type = CtrlCustom;
    d.initOnly = true;
    d.put = [this](int v) { SetRangeOpScope(*this, med::RangeOpTransposeCtrl, v); };
    t.push_back(d);
    t.push_back(CtrlDesc::Button(1336, [this] { med::edit_octaveUp(RangeOpScope(*this, med::RangeOpTransposeCtrl)); }));
    t.push_back(CtrlDesc::Button(1337, [this] { med::edit_octaveDown(RangeOpScope(*this, med::RangeOpTransposeCtrl)); }));
    t.push_back(CtrlDesc::Button(1338, [this] { med::edit_halfstepUp(RangeOpScope(*this, med::RangeOpTransposeCtrl)); }));
    t.push_back(CtrlDesc::Button(1339, [this] { med::edit_halfstepDown(RangeOpScope(*this, med::RangeOpTransposeCtrl)); }));
    // 1340 out-of-range notes, MED.cfg 2400 (init 0x443710: texts 526..528)
    d = CtrlDesc::Config(1340, CtrlCombo, 2400);
    d.init = [this] { SetItems(1340, {strings::Get(526), strings::Get(527), strings::Get(528)}); };
    t.push_back(d);
    return t;
}

} // namespace song
