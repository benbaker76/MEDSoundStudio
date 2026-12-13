#include "dialogs/song/FindReplaceDlg.h"

#include "dialogs/song/SongHelpers.h"

#include <med/BlockEdit.h>
#include <med/EditOps.h>

#include <utility>

namespace song {

namespace {

constexpr int kFindCell = 1353, kReplaceCell = 1352;

med::EditOps* Ops()
{
    return med::app().editOps.get();
}

// TrackerCellAndMaskClass (ui-framework's): 0x500 shows the note cell
// (wParam NoteCell*) and command cell (lParam CmdCell*), 0x501 reads them
// back; 0x502 shows the mask (lParam), 0x503 reads it (lParam uint16_t*).
void LoadCell(const ui::Dialog& dlg, int id, med::NoteCell& note, med::CmdCell& cmd, uint16_t mask)
{
    if (ui::CustomControl* c = dlg.CustomAt(id)) {
        c->Message(0x500, reinterpret_cast<uintptr_t>(&note), reinterpret_cast<intptr_t>(&cmd));
        c->Message(0x502, 0, mask);
    }
}

void SaveCell(const ui::Dialog& dlg, int id, med::NoteCell& note, med::CmdCell& cmd, uint16_t& mask)
{
    if (ui::CustomControl* c = dlg.CustomAt(id)) {
        c->Message(0x501, reinterpret_cast<uintptr_t>(&note), reinterpret_cast<intptr_t>(&cmd));
        c->Message(0x503, 0, reinterpret_cast<intptr_t>(&mask));
    }
}

} // namespace

// 0x443B50
FindReplaceDlg::FindReplaceDlg() : CtrlDescDialog(155, {})
{
    SetModal(false);
    table_ = Table();
}

// 0x443A10
void FindReplaceDlg::LoadFindPattern()
{
    if (med::EditOps* o = Ops())
        LoadCell(*this, kFindCell, o->findNote, o->findCmd, o->findMask);
}

// 0x443A60
void FindReplaceDlg::SaveFindPattern()
{
    if (med::EditOps* o = Ops())
        SaveCell(*this, kFindCell, o->findNote, o->findCmd, o->findMask);
}

// 0x443AB0
void FindReplaceDlg::LoadReplacePattern()
{
    if (med::EditOps* o = Ops())
        LoadCell(*this, kReplaceCell, o->replaceNote, o->replaceCmd, o->replaceMask);
}

// 0x443B00
void FindReplaceDlg::SaveReplacePattern()
{
    if (med::EditOps* o = Ops())
        SaveCell(*this, kReplaceCell, o->replaceNote, o->replaceCmd, o->replaceMask);
}

std::vector<CtrlDesc> FindReplaceDlg::Table()
{
    std::vector<CtrlDesc> t;
    CtrlDesc d;
    d.id = kFindCell;
    d.type = CtrlCustom;
    d.put = [this](int) { LoadFindPattern(); };
    d.onNotify = [this] { SaveFindPattern(); };
    t.push_back(d);
    d.id = kReplaceCell;
    d.put = [this](int) { LoadReplacePattern(); };
    d.onNotify = [this] { SaveReplacePattern(); };
    t.push_back(d);

    t.push_back(CtrlDesc::Button(1354, [this] {   // 0x4438A0: find pattern and mask cleared
        if (med::EditOps* o = Ops()) {
            o->findNote = {};
            o->findCmd.cmd = o->findCmd.arg1 = o->findCmd.arg2 = 0;
            o->findMask = 0;
        }
        RefreshControl(kFindCell);
    }));
    t.push_back(CtrlDesc::Button(1357, [] { med::edit_grabFindPattern(); }));
    t.push_back(CtrlDesc::Button(1356, [this] {   // 0x443900: replace pattern cleared
        if (med::EditOps* o = Ops()) {
            o->replaceNote = {};
            o->replaceCmd.cmd = o->replaceCmd.arg1 = o->replaceCmd.arg2 = 0;
            o->replaceMask = 0;
        }
        RefreshControl(kReplaceCell);
    }));
    t.push_back(CtrlDesc::Button(1358, [] { med::edit_grabReplacePattern(); }));
    t.push_back(CtrlDesc::Button(1355, [this] {   // 0x443960: find <-> replace
        if (med::EditOps* o = Ops()) {
            std::swap(o->findNote, o->replaceNote);
            std::swap(o->findCmd, o->replaceCmd);
            std::swap(o->findMask, o->replaceMask);
        }
        RefreshControl(kReplaceCell);
        RefreshControl(kFindCell);
    }));
    // 1359 the scope: getter 0x443890 (0), writer 0x444540, reader 0x444560
    d = {};
    d.id = med::RangeOpReplaceCtrl;
    d.type = CtrlCustom;
    d.initOnly = true;
    d.put = [this](int v) { SetRangeOpScope(*this, med::RangeOpReplaceCtrl, v); };
    t.push_back(d);
    t.push_back(CtrlDesc::Button(115, [] { med::edit_findPrevious(); }));    // 0x447380
    t.push_back(CtrlDesc::Button(1524, [] { med::edit_findNext(); }));       // 0x447390
    t.push_back(CtrlDesc::Button(1528, [this] { med::edit_replaceAll(RangeOpScope(*this, med::RangeOpReplaceCtrl)); }));
    return t;
}

} // namespace song
