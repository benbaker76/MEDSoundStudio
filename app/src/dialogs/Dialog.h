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
// MED's modeless dialogs (CreateDialog: the synth editor, the sequence
// lists) call SetModal(false) before Show. A dialog MED showed as a window
// of its own that is a docked panel here (the MIDI message editor) is
// Embed-ded: its panel shows D<id>Body.
//
// MED's custom window classes in a dialog are CustomControls
// (dialogs/CustomControls.h), created with the dialog; Custom<T>(id) is the
// port's GetDlgItem for them.
//
// Edits behave as MED's edit subclass made them (EditSubclass 0x44EC70):
// Enter, Tab and losing the focus commit (OnCommand(id, EN_KILLFOCUS), MED's
// 0x810A), Esc reverts (OnCommand(id, EN_REVERT), MED's 0x810B); a click on
// another control commits a changed edit first (Win32's EN_KILLFOCUS as the
// focus moved). SetEditSubclassed(id, false) gives Win32's plain edit
// (Enter / Esc press the default / cancel button).
//
// MED's control tables (CtrlDesc, framework/CtrlDesc.h): a dialog whose
// port returns one from ControlTable() gets MED's DialogManager behaviour
// (framework/DialogManager.h): values shown when it opens and whenever
// refreshControl names them, read back and clamped when the controls are
// used. Its edits outside the table are plain, as in MED.
//
// Tooltips: a modeless dialog shows MED's balloon texts over its controls
// while ShowBalloonHelp is on (MDialog::addTooltip 0x451A80).
#pragma once

#include "dialogs/CustomControls.h"
#include "framework/CtrlDesc.h"

#include "main.h"   // generated from ui/main.slint (DlgCtrl)

#include <functional>
#include <map>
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
constexpr int EN_REVERT = 0x810B;     // Esc in an edit: MED's edit subclass 0x810B (added by ui-framework)

class Dialog {
public:
    explicit Dialog(int resourceId);
    virtual ~Dialog();
    Dialog(const Dialog&) = delete;
    Dialog& operator=(const Dialog&) = delete;

    // Shows the dialog (MDialog::run): OnInit, then the controls go live.
    // Ownership goes to the dialog layer until it closes.
    static void Show(std::unique_ptr<Dialog> dlg);
    // The same for a dialog docked in a panel (its D<id>Body): no frame,
    // never shown by the dialog layer; End takes it out again.
    static void Embed(std::unique_ptr<Dialog> dlg);
    // Before Show: false for a modeless dialog (the window stays usable).
    void SetModal(bool modal);
    bool Modal() const { return modal_; }
    // EndDialog: closes with this result; onClosed(result) follows.
    void End(int result);
    std::function<void(int result)> onClosed;

    int ResourceId() const { return resId_; }
    // SendMessage(hDlg, WM_COMMAND, MAKEWPARAM(id, code), ...).
    void SendCommand(int id, int code) { OnCommand(id, code); }

    // GetDlgItem for a custom control: the port of its class, or nullptr
    // (no such id, or another class).
    template <typename T>
    T* Custom(int id) const
    {
        auto it = customs_.find(id);
        return it == customs_.end() ? nullptr : dynamic_cast<T*>(it->second.get());
    }
    CustomControl* CustomAt(int id) const { return Custom<CustomControl>(id); }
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
    // ShowWindow on the control at a template index: MED's GetWindow(ctrl,
    // GW_HWNDNEXT) walks also reached static texts, which have no id.
    void ShowControlAt(int index, bool visible);   // added by ui-dlg-song
    int IndexOf(int id) const { return index(id); }   // added by ui-dlg-song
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
    // A list's row marked with a small triangle (MED's sequence lists mark
    // the playing entry): -1 none (but the column kept), -2 no column.
    void SetListMarker(int id, int row);

    // ---- added by ui-framework --------------------------------------------
    // MED's control table (MDialog vfunc +44, 0-terminated), nullptr: none.
    virtual CtrlDesc* ControlTable() { return nullptr; }
    // EditSubclass::install / not: Enter, Tab, Esc as MED's subclass made
    // them (the default), or Win32's own.
    void SetEditSubclassed(int id, bool on);
    // EM_LIMITTEXT (0: no limit).
    void SetTextLimit(int id, int chars);
    // MDialog::addTooltip (0x451A80) / removeTooltip (0x44EBF0) /
    // removeAllTooltips (0x451000): MED's balloon text over the control,
    // for a modeless dialog with ShowBalloonHelp on.
    void AddTooltip(int id);
    void RemoveTooltip(int id);
    void RemoveAllTooltips();
    // WM_HELP (F1): the dialog's help topic (framework/HelpTexts.h).
    virtual void OnHelp();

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

    void attachCustoms();
    void detachCustoms();
    void opened();                 // initControls and tooltips, before OnInit
    void applyTooltips();
    bool isEdit(int id) const;
    void commitDirtyEdits(int except);
    void commitTypedSpins(int except);

    int resId_;
    const generated::DialogTemplate* tmpl_;
    std::shared_ptr<slint::VectorModel<DlgCtrl>> model_;
    bool modal_ = true;
    bool embedded_ = false;
    std::map<int, std::unique_ptr<CustomControl>> customs_;   // by control id
    std::map<int, int> customIndex_;                          // id -> model index
    std::map<int, int> textLimit_;                            // EM_LIMITTEXT by id
    std::vector<int> tooltips_;                               // MDialog+8: ids with a tooltip
    std::map<int, int> typedSpins_;                           // up-downs: numbers typed, not set yet (the port's)
    std::vector<int> dirtyEdits_;                             // typed in since their last commit
};

// Routes the generated dialogs' events (DialogEvents) to the open dialogs.
void InitDialogs();
// Closes every open dialog without its onClosed (at exit, before the window goes).
void CloseAllDialogs();
// The open dialog with this resource id, nullptr if none.
Dialog* OpenDialog(int resourceId);
// The open dialogs in the order they opened (DialogManager's vector; added by ui-framework).
std::vector<Dialog*> OpenDialogs();
template <typename T>
T* OpenDialogAs(int resourceId)
{
    return dynamic_cast<T*>(OpenDialog(resourceId));
}

} // namespace ui
