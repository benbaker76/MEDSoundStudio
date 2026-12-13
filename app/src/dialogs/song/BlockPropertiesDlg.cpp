#include "dialogs/song/BlockPropertiesDlg.h"

#include "dialogs/song/SongHelpers.h"

#include <med/Host.h>

namespace song {

namespace {

// byte_DC13E8 / dword_DC13EC: the track bar's value while it is dragged.
bool g_tracksTracking = false;
int g_tracksTrackValue = 0;

// The current block (SubSong +0 [position.block]), or null.
med::Block* CurBlock()
{
    med::SubSong* ss = CurSubSong();
    if (!ss)
        return nullptr;
    const unsigned b = unsigned(PosField(&med::PlayPosition::block));
    return b < ss->blocks.size() ? ss->blocks[b].get() : nullptr;
}

// 0x4561A0 / 0x4562A0: Block::resize (0x433BD0, 0 keeps a dimension), then SongChanged(1).
void ResizeCurBlock(int lines, int tracks)
{
    med::Block* b = CurBlock();
    if (!b)
        return;
    b->resize(lines, tracks);
    med::host().notify(med::MainMsg::SongChanged, 0, 1);
}

} // namespace

// 0x454EF0
BlockPropertiesDlg::BlockPropertiesDlg() : CtrlDescDialog(118, {})
{
    SetModal(false);
    table_ = Table();
}

std::vector<CtrlDesc> BlockPropertiesDlg::Table()
{
    std::vector<CtrlDesc> t;
    CtrlDesc d;

    // 1064: the block's name (0x455FC0 / 0x456040 Block::setName)
    d.id = 1064;
    d.type = CtrlString;
    d.getText = [](bool* en) -> std::string {
        *en = CurSong() != nullptr;
        med::Block* b = CurBlock();
        return b ? b->name : std::string();
    };
    d.setText = [](const std::string& s) {
        if (med::Block* b = CurBlock())
            b->setName(s);
    };
    t.push_back(d);

    // 1066 / 1071: tracks, 1..64 (0x4560C0; the track bar's setter 0x456110,
    // the edit's 0x4561A0; init initTrackbarRange64 0x454F20)
    auto tracksGet = [](bool* en) {
        *en = CurSong() != nullptr;
        if (!*en)
            return 0;
        if (g_tracksTracking)
            return g_tracksTrackValue;
        med::Block* b = CurBlock();
        return b ? b->numTracks : 0;
    };
    d = {};
    d.id = 1066;
    d.type = CtrlTrackBar;
    d.min = 1;
    d.max = 64;
    d.get = tracksGet;
    // 0x456110 (nanomites): while the thumb is dragged (SB_THUMBTRACK) MED
    // kept the value and refreshed 1071 only; the port's track bar reports
    // positions, each one applied.
    d.set = [](int v) {
        g_tracksTracking = false;
        ResizeCurBlock(0, v);
    };
    d.init = [this] {   // 0x454F20: TBM_SETRANGE 1..64, TBM_SETTICFREQ 4
        g_tracksTracking = false;
        SetRange(1066, 1, 64);
    };
    t.push_back(d);

    d = {};
    d.id = 1071;
    d.type = CtrlUnsigned;
    d.min = 1;
    d.max = 64;
    d.get = tracksGet;
    d.set = [](int v) { ResizeCurBlock(0, v); };   // 0x4561A0
    t.push_back(d);

    // 1067 / 1068: lines, 1..9999 (0x456220 / 0x4562A0)
    d = {};
    d.id = 1067;
    d.type = CtrlUnsigned;
    d.min = 1;
    d.max = 9999;
    d.get = [](bool* en) {
        *en = CurSong() != nullptr;
        med::Block* b = *en ? CurBlock() : nullptr;
        return b ? b->numLines : 0;
    };
    d.set = [](int v) { ResizeCurBlock(v, 0); };
    t.push_back(d);
    t.push_back(CtrlDesc::Spin(1068));

    // 1069 / 1070: command pages, 1..9999 (0x456320 / 0x4563A0 Block::setNumCmdPages)
    d = {};
    d.id = 1069;
    d.type = CtrlUnsigned;
    d.min = 1;
    d.max = 9999;
    d.get = [](bool* en) {
        *en = CurSong() != nullptr;
        med::Block* b = *en ? CurBlock() : nullptr;
        return b ? b->numCmdPages : 0;
    };
    d.set = [](int v) {
        med::Block* b = CurBlock();
        if (!b)
            return;
        b->setNumCmdPages(v);
        med::host().notify(med::MainMsg::SongChanged, 0, 1);
    };
    t.push_back(d);
    t.push_back(CtrlDesc::Spin(1070));
    return t;
}

} // namespace song
