// MED's dialog control tables (CtrlDesc, 40 bytes, MDialog+72 from the
// dialog's vfunc +44 getControlTable, 0-terminated): each entry binds a
// control to a value (mostly a MED.cfg option) through callbacks, and
// DialogManager does the rest: ranges and limits when the dialog opens
// (MDialog::initControls 0x451C20), showing the value (the per-control
// refresh 0x44EEB0, DialogManager::refreshControl 0x451E00 for every open
// dialog showing the control), reading the control back when it is used
// (handleControlCommand 0x452080 on BN_CLICKED / CBN_SELCHANGE / the edit
// subclass's 0x810A; handleScroll 0x4522D0 for spins, scroll bars and
// track bars) and clamping to the option's range.
//
// A dialog's port returns its table from ui::Dialog::ControlTable():
//
//     static ui::CtrlDesc kTable[] = {
//         ui::CtrlDesc(1101, ui::CtrlType::Edit).Get(...).Show(ui::ctrl::ShowSigned)
//             .Set(...).Read(ui::ctrl::ReadSigned).Setting(2201),
//         {},   // id 0 ends it
//     };
//     ui::CtrlDesc* ControlTable() override { return kTable; }
//
// The callbacks: get(setting, &enabled) the value to show (and whether the
// control is enabled), show(dialog, desc, value) puts it in the control,
// read(dialog, desc) takes it from the control, set(setting, value) stores
// it; `setting` is the entry's setting id, or its control id when 0. An
// edit (type 3) moves text: getText / setText (read: the control's text).
#pragma once

#include <cstdint>
#include <functional>
#include <string>

namespace ui {

class Dialog;

// The low word of CtrlDesc +4 (the meanings MED's framework code tests).
namespace CtrlType {
constexpr uint32_t Edit = 3;        // EM_LIMITTEXT(max), edit subclass, text values
constexpr uint32_t Button = 4;      // set(id, 0) when clicked, nothing read
constexpr uint32_t ScrollBar = 7;
constexpr uint32_t Spin = 8;        // an up-down: its buddy (the previous entry) holds the value
constexpr uint32_t Radio = 10;      // a further button of the radio group the entry before starts
constexpr uint32_t TrackBar = 12;
constexpr uint32_t ScrollBar2 = 13;
constexpr uint32_t Updating = 0x80000000u;   // bit 31: its setter is running
} // namespace CtrlType

struct CtrlDesc {
    using GetFn = std::function<int(int setting, bool* enabled)>;
    using ShowFn = std::function<void(Dialog&, CtrlDesc&, int value)>;
    using SetFn = std::function<void(int setting, int value)>;
    using ReadFn = std::function<int(Dialog&, CtrlDesc&)>;
    using InitFn = std::function<void(Dialog&, CtrlDesc&)>;
    using GetTextFn = std::function<std::string(int setting, bool* enabled)>;
    using SetTextFn = std::function<void(int setting, const std::string& text)>;

    int id = 0;            // +0  0 ends the table
    uint32_t type = 0;     // +4  CtrlType (low word) | Updating
    GetFn get;             // +8
    ShowFn show;           // +12
    SetFn set;             // +16
    ReadFn read;           // +20
    int minimum = 0;       // +24
    int maximum = 0;       // +28 (an edit: its text limit)
    int setting = 0;       // +32 Config id
    InitFn init;           // +36 at initControls / reinitControl
    // type 3: the value is text (MED passed char* through get / set)
    GetTextFn getText;
    SetTextFn setText;

    CtrlDesc() = default;
    CtrlDesc(int ctrlId, uint32_t ctrlType) : id(ctrlId), type(ctrlType) {}
    // Builders for tables.
    CtrlDesc& Get(GetFn f) { get = std::move(f); return *this; }
    CtrlDesc& Show(ShowFn f) { show = std::move(f); return *this; }
    CtrlDesc& Set(SetFn f) { set = std::move(f); return *this; }
    CtrlDesc& Read(ReadFn f) { read = std::move(f); return *this; }
    CtrlDesc& Range(int lo, int hi) { minimum = lo; maximum = hi; return *this; }
    CtrlDesc& Setting(int s) { setting = s; return *this; }
    CtrlDesc& Init(InitFn f) { init = std::move(f); return *this; }
    CtrlDesc& GetText(GetTextFn f) { getText = std::move(f); return *this; }
    CtrlDesc& SetText(SetTextFn f) { setText = std::move(f); return *this; }

    uint32_t kind() const { return type & 0xFFFF; }
};

} // namespace ui
