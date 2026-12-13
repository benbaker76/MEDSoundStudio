// MED's data-bound dialog controls for the song / sequence / edit dialogs:
// each of MED's dialogs handed the DialogManager (g_app+552, 0x451B30..
// 0x452640) a 0-terminated CtrlDesc[] (40 bytes: id, type, value getter
// +8, control writer +12, setter +16, control reader +20, min / max
// +24 / +28, MED.cfg setting +32, init callback +36), and the manager did
// the rest generically:
//
//   refresh (loc_44EEB0): v = getter(setting or id, &enabled); writer(ctrl, v);
//                         EnableWindow(ctrl, enabled)
//   WM_COMMAND / 0x810A (handleControlCommand 0x452080): v = reader(ctrl);
//                         clamp to min / max (or the setting's); setter(v); refresh
//   WM_xSCROLL (handleScroll 0x4522D0): the same for track bars, scroll bars
//                         and up-downs (an up-down sets its buddy, the entry before)
//
// The tables are data in MED.exe (read with a script: 0xD4FF18 transpose,
// 0xD50030 find & replace, ...), the getters / setters small functions near
// each dialog. A port gives the same table as CtrlDesc entries with the
// getters / setters as lambdas, each keeping its MED address in a comment.
//
// The generic part is the DialogManager's (ui-framework's); this is the
// subset these dialogs need, on ui::Dialog's control calls.
#pragma once

#include "dialogs/Dialog.h"

#include <med/Song.h>

#include <functional>
#include <stdexcept>
#include <string>
#include <vector>

namespace song {

// CtrlDesc::type (+4).
enum CtrlType : int {
    CtrlCustom = 0,     // a custom control, or a list box refreshed by `put`
    CtrlCheck = 1,      // BM_SETCHECK / BM_GETCHECK (0x44F0A0 / 0x44F0C0)
    CtrlSigned = 2,     // edit, signed number (setWindowTextSigned / 0x44F130)
    CtrlString = 3,     // edit or static, text (0x44F500 / getWindowTextAlloc)
    CtrlButton = 4,     // button: `click`; `get` gives only the enabled state
    CtrlUnsigned = 5,   // edit or static, unsigned number (setWindowTextUnsigned / 0x44F2B0)
    CtrlScrollBar = 7,  // setScrollRange / getScrollPos
    CtrlSpin = 8,       // up-down: the buddy is the entry before
    CtrlRadio = 9,      // first button of a radio group: value = index
    CtrlRadioMember = 10,
    CtrlCombo = 11,     // CB_SETCURSEL / CB_GETCURSEL (comboSetCurSel / 0x44F660)
    CtrlTrackBar = 12,  // TBM_SETPOS / TBM_GETPOS (0x44F1D0 / 0x44F1F0)
    CtrlSpinAlone = 13, // up-down without buddy (UDM_SETPOS 0x44F210)
    CtrlSignedTb = 14,  // edit beside a track bar, signed
    CtrlList = 15,      // LB_SETCURSEL / LB_GETCURSEL (0x44F680 / 0x44F6A0)
};

// What MED's setters threw (setValInvalidRange, TI CC6064) when they had to
// clamp: the text is shown, the control is refreshed.
struct SetValInvalidRange : std::runtime_error {
    using std::runtime_error::runtime_error;
};

struct CtrlDesc {
    int id = 0;
    int type = CtrlCustom;
    // +8: the value to show; *enabled starts true (MED's getters set it).
    std::function<int(bool* enabled)> get;
    // +16: store a value read from the control.
    std::function<void(int value)> set;
    // Type CtrlString: +8 / +16 with text.
    std::function<std::string(bool* enabled)> getText;
    std::function<void(const std::string&)> setText;
    // Type CtrlButton: +16 (MED called it with the control id and the dialog).
    std::function<void()> click;
    // +12 for CtrlCustom (list boxes refilled, custom controls written).
    std::function<void(int value)> put;
    // CtrlCustom: WM_COMMAND from the control (codes 0 / 1): MED's reader
    // (+20) then setter (+16), without a refresh.
    std::function<void()> onNotify;
    // Written at init only: MED's getter returned a constant (0) and its
    // writer reset the control, which MED only did at init.
    bool initOnly = false;
    // +36: called once at init and by reinitControl (fills combo boxes ...).
    std::function<void()> init;
    int min = 0, max = 0;   // +24 / +28: min == max means no clamping
    int setting = 0;        // +32: a MED.cfg option (med::Config) bound to the control
    int limitText = 0;      // +28 of a string edit: EM_LIMITTEXT

    // Shorthands for the tables.
    static CtrlDesc Config(int id, int type, int setting);
    static CtrlDesc Button(int id, std::function<void()> click, std::function<int(bool*)> get = {});
    static CtrlDesc Spin(int id);
    static CtrlDesc RadioMember(int id);
};

class CtrlDescDialog : public ui::Dialog {
public:
    CtrlDescDialog(int resourceId, std::vector<CtrlDesc> table);
    ~CtrlDescDialog() override;

    // DialogManager::refreshControl (0x451E00) for this dialog's entry.
    void RefreshControl(int id);
    // DialogManager::reinitControl (0x451E80): the init callback, then refresh.
    void ReinitControl(int id);
    void RefreshAll();
    bool Binds(int id) const { return find(id) >= 0; }

    // The open CtrlDescDialogs that bind this id (DialogManager::findControl
    // over the open dialogs, 0x451B30).
    static void RefreshEverywhere(int id, bool reinit = false);
    static void RefreshAllOpen();
    // After a setter or button: the open dialogs re-read their controls,
    // then the hook (the sequence windows' list check).
    static void AfterChange();
    static void SetAfterChangeHook(std::function<void()> fn) { afterChange_ = std::move(fn); }

protected:
    // MDialog::initControls (0x451C20): ranges, text limits, init callbacks,
    // then every control refreshed. Ports call it from OnInit.
    void InitControls();
    void OnInit() override { InitControls(); }
    void OnCommand(int id, int code) override;
    void OnScroll(int id, int pos) override;

    // Runs a setter as MED's handlers did: SetValInvalidRange and OM_Error
    // are shown as message boxes.
    static void Guarded(const std::function<void()>& fn);

    int find(int id) const;
    std::vector<CtrlDesc> table_;

private:
    void store(CtrlDesc& d, int value);
    static inline std::function<void()> afterChange_;
    bool initializing_ = false;
};

// The current song (g_app+1572) and its current sub-song (+10356), or null.
med::Song* CurSong();
med::SubSong* CurSubSong();
// The playing sequence being edited (SubSong +24 [position.playSeq]), or null.
med::PlaySeq* CurPlaySeq();

} // namespace song
