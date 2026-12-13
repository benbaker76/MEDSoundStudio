// A dialog from MED.exe's DIALOG resources (app/ui/generated/dialogs.slint),
// in place of MED's MDialog (0x451830 ctor, 0x452EF0 run) and the Win32
// calls its dialog procedures made. A port of one of MED's dialogs derives
// from Dialog and keeps MED's code shape: OnInit for WM_INITDIALOG,
// OnCommand(id, code) for WM_COMMAND, OnScroll for WM_HSCROLL / WM_VSCROLL /
// up-down changes, and the control calls below by MED's control ids.
//
// MED ran its dialogs modally (DialogBoxParam: run() returned IDOK /
// IDCANCEL). Here a dialog is shown over the window and the event loop goes
// on: what MED did after run() returned goes in the onClosed callback.
#pragma once

#include "main.h"   // generated from ui/main.slint (DlgCtrl)

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace generated {
struct DialogTemplate;
}

namespace ui {

constexpr int IDOK = 1;
constexpr int IDCANCEL = 2;
// WM_COMMAND notification codes the generated dialogs send.
constexpr int BN_CLICKED = 0;
constexpr int CBN_SELCHANGE = 1, LBN_SELCHANGE = 1;
constexpr int LBN_DBLCLK = 2;
constexpr int EN_KILLFOCUS = 0x200;   // also Enter / Tab: MED's edit subclass commit 0x810A
constexpr int EN_CHANGE = 0x300;

class Dialog {
public:
    explicit Dialog(int resourceId);
    virtual ~Dialog();
    Dialog(const Dialog&) = delete;
    Dialog& operator=(const Dialog&) = delete;

    // Shows the dialog (MDialog::run): OnInit, then the controls go live.
    // Ownership goes to the dialog layer until it closes.
    static void Show(std::unique_ptr<Dialog> dlg);
    // EndDialog: closes with this result; onClosed(result) follows.
    void End(int result);
    std::function<void(int result)> onClosed;

    int ResourceId() const { return resId_; }
    void SetTitle(const std::string& title);

    // ---- controls by MED's control id (SetDlgItemText ... ) -----------------
    bool Has(int id) const { return index(id) >= 0; }
    void SetText(int id, const std::string& text);
    std::string Text(int id) const;
    void SetInt(int id, int value);                // SetDlgItemInt
    int Int(int id, bool* ok = nullptr) const;     // GetDlgItemInt
    void Check(int id, bool checked);              // CheckDlgButton
    bool Checked(int id) const;                    // IsDlgButtonChecked
    void CheckRadio(int first, int last, int id);  // CheckRadioButton
    void Enable(int id, bool enabled);             // EnableWindow(GetDlgItem)
    bool Enabled(int id) const;
    void ShowControl(int id, bool visible);        // ShowWindow(GetDlgItem)
    // Up-downs, track bars, scroll bars (UDM_SETRANGE / TBM_SETRANGE / SBM_SETRANGE ...).
    void SetRange(int id, int minimum, int maximum);
    void SetPos(int id, int pos);
    int Pos(int id) const;
    // Combo and list boxes (CB_/LB_ RESETCONTENT, ADDSTRING, SETCURSEL, GETCURSEL ...).
    void ResetContent(int id);
    int AddString(int id, const std::string& text);
    void SetItems(int id, const std::vector<std::string>& items);
    void SetCurSel(int id, int index);
    int CurSel(int id) const;
    int Count(int id) const;

protected:
    // WM_INITDIALOG.
    virtual void OnInit() {}
    // WM_COMMAND. The default ends the dialog on IDOK / IDCANCEL.
    virtual void OnCommand(int id, int code);
    // A scroll / up-down / track bar position (already stored).
    virtual void OnScroll(int id, int pos) { (void)id; (void)pos; }
    // An edit's text as it is typed (already stored).
    virtual void OnText(int id, const std::string& text) { (void)id; (void)text; }

private:
    friend struct DialogLayerAccess;
    int index(int id) const;
    DlgCtrl get(int id) const;
    void put(int id, const DlgCtrl& c);

    int resId_;
    const generated::DialogTemplate* tmpl_;
    std::shared_ptr<slint::VectorModel<DlgCtrl>> model_;
};

// Routes the generated dialogs' events (DialogEvents) to the open dialogs.
void InitDialogs();
// The open dialog with this resource id, nullptr if none.
Dialog* OpenDialog(int resourceId);

} // namespace ui
