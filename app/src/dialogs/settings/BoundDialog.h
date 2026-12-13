// MED's data-bound dialogs (notes_03.md "Data-binding dialog framework"):
// a dialog hands MDialog a 0-terminated table of 40-byte CtrlDesc entries
// (its getControlTable virtual, vftable +44), and the DialogManager does the
// rest generically:
//
//   MDialog::initControls 0x451C20       ranges, edit limits, the Config
//                                        entry's min / max and ctrlId, init
//                                        callbacks
//   per-control refresh 0x44EEB0         value getter (+8) -> control (+12)
//   DialogManager::handleControlCommand  control (+20) -> clamp -> setter (+16)
//     0x452080                           -> refresh when clamped
//   DialogManager::handleScroll 0x4522D0 scroll bars, track bars, up-downs
//
// The settings, MIDI and message-editor dialogs are such tables; this is that
// machinery on ui::Dialog, with each table written as MED's (the same
// control ids, types, settings and ranges). DialogManager::refreshControl /
// reinitControl (0x451E00 / 0x451E80) reach the open tables through
// ui::OnRefreshControl.
//
// The table's callbacks are MED's own functions (most of them unnamed
// thunks in MED.exe, ported from the disassembly where they are used).
#pragma once

#include "dialogs/Dialog.h"

#include <cstdint>
#include <exception>
#include <functional>
#include <memory>
#include <utility>
#include <string>
#include <vector>

namespace settings {

// CtrlDesc +4, the control's kind (low word).
enum class Ctl : int {
    Custom = 0,     // a custom class; show / read given
    Check = 1,      // BM_SETCHECK / BM_GETCHECK
    Signed = 2,     // edit, "%ld"
    Text = 3,       // edit or static, text
    Button = 4,     // push button: the setter is the action
    Unsigned = 5,   // edit, "%lu"
    Hex = 6,        // static, "%02lX"
    ScrollBar = 7,  // SB_CTL scroll bar (range from min / max)
    Spin = 8,       // up-down buddy of the entry before it
    RadioFirst = 9, // first radio button of a group: the value is the index
    Radio = 10,     // a further radio button of the group above
    Combo = 11,     // CB_SETCURSEL / CB_GETCURSEL
    TrackBar = 12,  // TBM_SETPOS / TBM_GETPOS
    SpinAlone = 13, // up-down without a buddy entry
    SignedTb = 14,  // edit beside a track bar, "%ld"
    List = 15,      // LB_SETCURSEL / LB_GETCURSEL
    MidiBank = 16,  // edit, a bank number shown as n or msb/lsb
};

struct CtrlDesc {
    int id = 0;                                                       // +0
    Ctl type = Ctl::Custom;                                           // +4
    // +8: the value for the control (key = setting or control id); `ok`
    // false leaves the control as it is (a button: disables it).
    std::function<int32_t(int key, bool& ok)> value;
    std::function<std::string(int key, bool& ok)> text;               // +8 of a text control
    // +16: stores what the user entered; a button's action. May throw
    // med::OptFuncInvalidValue to refuse it.
    std::function<void(int key, int32_t v)> set;
    std::function<void(int key, const std::string& v)> setText;
    std::function<void()> click;
    // +12 / +20 of a custom control (the messages MED sent it).
    std::function<void(ui::Dialog& d, int id, int32_t v)> show;
    std::function<int32_t(ui::Dialog& d, int id)> read;
    int32_t min = 0;                                                  // +24
    int32_t max = 0;                                                  // +28
    int32_t setting = 0;                                              // +32 Config id
    std::function<void(ui::Dialog& d, int id)> init;                  // +36
};

// The table entries MED's dialogs used most: a control bound to a Config
// option (getter 0x44F6C0 Config::getValue, setter 0x44F6E0 Config::set
// quiet) and the ones without a value.
CtrlDesc CfgCheck(int id, int setting);
CtrlDesc CfgSigned(int id, int setting);
CtrlDesc CfgCombo(int id, int setting, std::function<void(ui::Dialog&, int)> init = {});
CtrlDesc CfgRadio(int id, int setting);
CtrlDesc RadioMember(int id);
CtrlDesc SpinOf(int id);
CtrlDesc Button(int id, std::function<void()> action);

class BoundDialog : public ui::Dialog {
public:
    BoundDialog(int resourceId, std::vector<CtrlDesc> table);
    ~BoundDialog() override;

    // DialogManager::refreshControl / reinitControl for this dialog's
    // controls with the id.
    void RefreshCtrl(int id);
    void ReinitCtrl(int id);
    void RefreshAllCtrls();
    // DialogManager::setSpinPos 0x452010: UDM_SETPOS on an up-down entry.
    void SetSpinPos(int id, int pos);

    // The open bound dialogs (for the refresh subscription).
    static const std::vector<BoundDialog*>& Open();

protected:
    // MDialog's WM_INITDIALOG: the table's initControls, then every control
    // shows its value.
    void OnInit() override;
    // MDialog::onCommand 0x4526F0: IDOK -> OnOK (vftable +4), IDCANCEL ->
    // OnCancel (+8), then the dialog ends; other ids -> the table.
    void OnCommand(int id, int code) override;
    void OnScroll(int id, int pos) override;
    virtual void OnOK() {}
    virtual void OnCancel() {}

    std::vector<CtrlDesc>& Table() { return table_; }
    CtrlDesc* Find(int id);

private:
    int indexOf(int id) const;
    void initControls();
    void refreshAt(size_t i);
    void showValue(size_t i, int32_t v);
    int32_t readValue(size_t i, int clickedId);
    bool handleControlCommand(int id, int code);
    bool handleScroll(int id, int pos);

    std::vector<CtrlDesc> table_;
};

// MDialog::show (0x452EF0) for MED's modeless dialogs (the cmd_* handlers
// constructed them with modal = 0): an open one stays as it is (MED brought
// it to the top), otherwise a new one is shown.
template <typename T, typename... Args>
void ShowModeless(int resourceId, Args&&... args)
{
    if (ui::OpenDialog(resourceId))
        return;
    auto dlg = std::make_unique<T>(std::forward<Args>(args)...);
    dlg->SetModal(false);
    ui::Dialog::Show(std::move(dlg));
}

// DialogManager::refreshControl (0x451E00) / reinitControl (0x451E80) as
// MED's dialog code called them: every open dialog and panel showing the
// control re-reads it, the command states too.
void RefreshControl(int id);
void ReinitControl(int id);

// The parts of g_app these dialogs use (MidiOut +2612, MidiIn +23020,
// PatchNames +2568, ProgKeys +23836, EditOps +2564) as OctaMEDApp's
// constructor made them: made here if the program has not made them yet.
// TODO(integration): ui-main (OctaMEDApp) / ui-vst-midi (MIDI devices first)
// own their creation at start-up.
void EnsureAppParts();

// OM_Error::report (0x45F8C0 ...): the error's text in a message box.
void ReportError(const std::exception& e);

// Where the mouse is, in window coordinates (logical px): popups that stand
// in for MED's common dialogs open there (the button just clicked).
void MousePos(float& x, float& y);

// The Win.* theme colours (app/ui/win.slint) the GL-drawn controls use to
// look like the Slint ones beside them (0xRRGGBB).
struct WinPalette {
    uint32_t face, window, text, disabledText, button, buttonBorder, pressed, highlight, fieldBorder, frame;
};
WinPalette Palette();

// COLORREF (0x00BBGGRR) <-> the canvas' 0xRRGGBB.
inline uint32_t ColorRefToRgb(uint32_t c)
{
    return ((c & 0xFF) << 16) | (c & 0xFF00) | ((c >> 16) & 0xFF);
}
inline uint32_t RgbToColorRef(uint32_t c) { return ColorRefToRgb(c); }

} // namespace settings
