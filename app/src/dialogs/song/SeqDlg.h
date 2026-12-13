// SeqDlg (vftable B5F01C): the common part of MED's four list dialogs,
// Playing Sequence (120), Section Sequence (122), Block List (123) and
// Songs In Current Module (151). Each is a modeless, sizable dialog around
// an owner-drawn LBS_NODATA list box: MED set only the item count
// (LB_SETCOUNT) and drew each item from the song (drawItem 0x48CC80):
//
//     [arrow at the current item] "%04lu: " index+1, or "%04lu: %04lu "
//     index+1, getItemValue(index), then getItemText(value - 1, index)
//
// Here the list box gets those texts as items; the arrow (a 10x10 bitmap,
// resource 0x79) is a "> " prefix.
//
// Virtuals (MED's vtable offsets): +52 onSelect(index) (double click),
// +56 getItemValue, +60 getItemText, +64 after a selection change,
// +68 getCurrentIndex.
#pragma once

#include "dialogs/song/CtrlDescDialog.h"

#include <string>

namespace song {

class SeqDlg : public CtrlDescDialog {
public:
    // MED's +96 list id, +100 up-down id (0: none), +104 / +108 the ids
    // refreshed when the selection changes.
    SeqDlg(int resourceId, int listId, int spinId, int cmdId1, int cmdId2);

    int ListId() const { return listId_; }
    // LB_GETCURSEL, -1 when nothing is selected.
    int ListSelection() const { return CurSel(listId_); }
    // 0x501 (wParam 0 / 1): the current-item marker follows getCurrentIndex.
    void UpdateCurrentMarker();
    // LB_SETCOUNT with the selection kept: the items again.
    void FillList(int count);
    // LB_SETTOPINDEX: Slint's list box has no scroll position to set.
    void SetTopIndex(int index);

    // 0x48D2B0 SeqDlg::getSelection: the selection of the dialog's list,
    // else its current item (0x502); 0 when the dialog is not open (MED's
    // SendDlgItemMessage to a null window).
    static int GetSelection(int dialogId);

protected:
    // 0x48CBC0 SeqDlg::onInitDialog: the up-down's range 0..0x7FFF.
    void OnInit() override;
    // 0x48CEB0 SeqDlg::dialogProc: the list's notifications.
    void OnCommand(int id, int code) override;

    virtual void OnSelect(int index) = 0;                      // +52
    virtual int GetItemValue(int index) = 0;                   // +56
    virtual std::string GetItemText(int value, int index) = 0; // +60
    virtual void AfterSelChange() {}                           // +64
    virtual int GetCurrentIndex() = 0;                         // +68

    // 0x48CC80 SeqDlg::drawItem's text.
    std::string ItemText(int index);

    int listId_;
    int spinId_;
    int cmdId1_, cmdId2_;
    int current_ = 0;   // +92 the item with the arrow
    int count_ = 0;
};

// The port of the main window's check after every position / song change
// (part of OctaMEDWin's display update, 0x4B6xxx, which called
// BlockListDlg::refresh / PlaySeqDlg::refresh / SectionSeqDlg::refresh or
// refreshControl(1119 / 1082 / 1106) when the counts changed): `force`
// refreshes everything.
void RefreshSeqDialogs(bool force);

} // namespace song
