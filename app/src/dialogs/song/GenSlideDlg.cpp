#include "dialogs/song/GenSlideDlg.h"

#include "dialogs/song/CommandSelectCtrl.h"
#include "dialogs/song/SongHelpers.h"

#include <med/EditOps.h>

namespace song {

namespace {

constexpr int kStart = 0x56E, kEnd = 0x56F;   // 1390 / 1391

} // namespace

// 0x44DEC0
GenSlideDlg::GenSlideDlg() : CtrlDescDialog(162, {})
{
    SetModal(false);
    table_ = Table();
}

void GenSlideDlg::OnInit()
{
    // the end picker's style has bit 0: no combo box (WM_CREATE 0x44C8A0)
    if (CommandSelectCtrl* c = Custom<CommandSelectCtrl>(kEnd))
        c->SetHasCombo(false);
    CtrlDescDialog::OnInit();
}

// 0x44DF50: the end picker takes the start's command.
void GenSlideDlg::OnStartCmdChanged()
{
    CommandSelectCtrl* s = Custom<CommandSelectCtrl>(kStart);
    CommandSelectCtrl* e = Custom<CommandSelectCtrl>(kEnd);
    if (!s || !e)
        return;
    int a = 0, b = 0;
    s->Message(0x502, 0, reinterpret_cast<intptr_t>(&a));
    e->Message(0x502, 0, reinterpret_cast<intptr_t>(&b));
    if (a != b)
        e->Message(0x503, 0, a);
}

// 0x44E430
void GenSlideDlg::OnOK()
{
    CommandSelectCtrl* s = Custom<CommandSelectCtrl>(kStart);
    CommandSelectCtrl* e = Custom<CommandSelectCtrl>(kEnd);
    if (!s || !e)
        return;
    int index = 0, start = 0, end = 0;
    s->Message(0x502, 0, reinterpret_cast<intptr_t>(&index));
    s->Message(0x500, 0, reinterpret_cast<intptr_t>(&start));
    e->Message(0x500, 0, reinterpret_cast<intptr_t>(&end));
    if (med::app().editOps)
        med::app().editOps->generateCmdSlide(index, uint32_t(start), uint32_t(end));
}

std::vector<CtrlDesc> GenSlideDlg::Table()
{
    std::vector<CtrlDesc> t;
    CtrlDesc d;
    // 1390: getter 0x44DF40 (0), writer 0x44DDC0, setter onStartCmdChanged, reader 0x44DDE0
    d.id = kStart;
    d.type = CtrlCustom;
    d.initOnly = true;
    d.put = [this](int v) {
        if (CommandSelectCtrl* c = Custom<CommandSelectCtrl>(kStart))
            c->SetPacked(v, false);
    };
    d.onNotify = [this] { OnStartCmdChanged(); };
    t.push_back(d);
    // 1391: getter 0x44DFD0 (0), setter nullsub 0x44DFE0
    d.id = kEnd;
    d.put = [this](int v) {
        if (CommandSelectCtrl* c = Custom<CommandSelectCtrl>(kEnd))
            c->SetPacked(v, false);
    };
    d.onNotify = nullptr;
    t.push_back(d);
    // 1392 Generate Slide: enabled with a song and a marked range (0x44DFF0)
    t.push_back(CtrlDesc::Button(1392, [this] { OnOK(); }, [](bool* en) {
        *en = CurSong() != nullptr && med::app().edit.rangeMarked;
        return 0;
    }));
    return t;
}

} // namespace song
