#include "dialogs/song/InsertCmdDlg.h"

#include "dialogs/song/CommandSelectCtrl.h"
#include "dialogs/song/SongHelpers.h"

#include <med/EditOps.h>

namespace song {

namespace {

constexpr int kPicker = 1389;

} // namespace

// 0x44E4E0
InsertCmdDlg::InsertCmdDlg() : CtrlDescDialog(161, {})
{
    SetModal(false);
    if (med::SubSong* ss = CurSubSong()) {
        const unsigned blk = unsigned(PosField(&med::PlayPosition::block));
        med::Block* b = blk < ss->blocks.size() ? ss->blocks[blk].get() : nullptr;
        const med::EditCursor& ed = med::app().edit;
        const int line = PosField(&med::PlayPosition::line);
        if (b && ed.cmdPage < b->numCmdPages && line < b->numLines && ed.track < b->numTracks) {
            const med::CmdCell& c = b->cmd(ed.cmdPage, line, ed.track);
            value_ = (c.cmd << 16) | uint16_t(c.arg2 + (c.arg1 << 8));
        }
    }
    table_ = Table();
}

std::vector<CtrlDesc> InsertCmdDlg::Table()
{
    std::vector<CtrlDesc> t;
    CtrlDesc d;
    // 1389: getter 0x44DE00 (this dialog's +76), writer 0x44DDC0 (0x501),
    // setter 0x44DE30 (+76 =), reader 0x44DDE0 (0x500)
    d.id = kPicker;
    d.type = CtrlCustom;
    d.initOnly = true;
    d.get = [this](bool*) { return value_; };
    d.put = [this](int v) {
        if (CommandSelectCtrl* c = Custom<CommandSelectCtrl>(kPicker))
            c->SetPacked(v, false);
    };
    d.onNotify = [this] {
        if (CommandSelectCtrl* c = Custom<CommandSelectCtrl>(kPicker))
            value_ = c->Packed();
    };
    t.push_back(d);
    // 1525 Insert Command: 0x44DE60, EditOps::fillRangeCommand with the picker's command
    t.push_back(CtrlDesc::Button(1525, [this] {
        CommandSelectCtrl* c = Custom<CommandSelectCtrl>(kPicker);
        if (!c)
            return;
        int v = 0;
        c->Message(0x500, 0, reinterpret_cast<intptr_t>(&v));
        if (med::app().editOps)
            med::app().editOps->fillRangeCommand(uint32_t(v));
    }));
    return t;
}

} // namespace song
