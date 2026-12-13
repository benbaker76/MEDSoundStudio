#include "dialogs/song/VolEchoDlg.h"

#include "App.h"

namespace song {

// 0x443BD0
VolEchoDlg::VolEchoDlg() : CtrlDescDialog(160, Table())
{
    SetModal(false);
}

std::vector<CtrlDesc> VolEchoDlg::Table()
{
    std::vector<CtrlDesc> t;
    t.push_back(CtrlDesc::Config(1379, CtrlSigned, 2600));
    t.push_back(CtrlDesc::Spin(1381));
    t.push_back(CtrlDesc::Config(1383, CtrlSigned, 2601));
    t.push_back(CtrlDesc::Spin(1385));
    // 1387 Generate Echo: 0x447420 -> 0x446450, the echo over the captured
    // range (cfg 2600 distance, 2601 minimum volume, command 0x0C). Its body
    // is Armadillo-nanomite protected and libmed has no port of it yet.
    // TODO(integration): EditOps volume echo 0x446450 (core-ops).
    t.push_back(CtrlDesc::Button(1387, [] { SetStatus("Volume Echo (0x446450) is not ported yet."); }));
    return t;
}

} // namespace song
