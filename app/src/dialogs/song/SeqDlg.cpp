#include "dialogs/song/SeqDlg.h"

#include <med/Host.h>

#include <cstdio>

namespace song {

namespace {

// The texts last given to each open list (the list is only rebuilt when
// they change, so its scroll position stays while playing).
std::vector<std::string>& Shown(int dialogId)
{
    static std::vector<std::string> shown[4];
    switch (dialogId) {
    case 120: return shown[0];
    case 122: return shown[1];
    case 123: return shown[2];
    default: return shown[3];
    }
}

} // namespace

SeqDlg::SeqDlg(int resourceId, int listId, int spinId, int cmdId1, int cmdId2)
    : CtrlDescDialog(resourceId, {}), listId_(listId), spinId_(spinId), cmdId1_(cmdId1), cmdId2_(cmdId2)
{
    Shown(resourceId).clear();
}

// 0x48CBC0
void SeqDlg::OnInit()
{
    // MED measured the list's bottom margin and the window size here for
    // onSize (0x48CC50) / WM_GETMINMAXINFO; the dialog is not sizable here.
    CtrlDescDialog::OnInit();
    if (spinId_)
        SetRange(spinId_, 0, 0x7FFF);
}

// 0x48CC80 SeqDlg::drawItem (the text part)
std::string SeqDlg::ItemText(int index)
{
    const int value = GetItemValue(index);
    const std::string text = GetItemText(value - 1, index);
    char prefix[48];   // MED: 20
    if (value)
        std::snprintf(prefix, sizeof prefix, "%04lu: %04lu ", (unsigned long)(index + 1), (unsigned long)value);
    else
        std::snprintf(prefix, sizeof prefix, "%04lu: ", (unsigned long)(index + 1));
    // MED drew its arrow bitmap (0x79) before the playing entry; the list
    // box draws a triangle in a column of its own (SetListMarker, FillList)
    return prefix + text;
}

void SeqDlg::FillList(int count)
{
    count_ = count;
    const int sel = CurSel(listId_);
    std::vector<std::string> items;
    items.reserve(size_t(count));
    for (int i = 0; i < count; i++)
        items.push_back(ItemText(i));
    std::vector<std::string>& shown = Shown(ResourceId());
    if (items != shown) {
        SetItems(listId_, items);
        shown = std::move(items);
    }
    if (sel != -1 && sel < count)
        SetCurSel(listId_, sel);
    else if (sel >= count)
        SetCurSel(listId_, -1);
    SetListMarker(listId_, current_ >= 0 && current_ < count ? current_ : -1);
}

void SeqDlg::UpdateCurrentMarker()
{
    current_ = GetCurrentIndex();
    FillList(count_);
}

void SeqDlg::SetTopIndex(int index)
{
    (void)index;   // no scroll position in Slint's list box (see the notes)
}

// 0x48D2B0
int SeqDlg::GetSelection(int dialogId)
{
    SeqDlg* d = ui::OpenDialogAs<SeqDlg>(dialogId);
    if (!d)
        return 0;
    const int sel = d->ListSelection();
    return sel != -1 ? sel : d->GetCurrentIndex();
}

// 0x48CEB0 SeqDlg::dialogProc, WM_COMMAND from the list
void SeqDlg::OnCommand(int id, int code)
{
    if (id != listId_) {
        CtrlDescDialog::OnCommand(id, code);
        return;
    }
    if (code == ui::LBN_SELCHANGE) {
        if (cmdId1_)
            RefreshControl(cmdId1_);
        if (cmdId2_)
            RefreshControl(cmdId2_);
        AfterSelChange();
        return;
    }
    if (code == ui::LBN_DBLCLK && CurSong()) {
        const int sel = CurSel(listId_);
        if (sel != -1) {
            OnSelect(sel);
            med::host().notify(med::MainMsg::RefreshPosition);
            RefreshSeqDialogs(false);
        }
    }
}

} // namespace song
