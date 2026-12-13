// MIDIMsgEdDlg (DIALOG 173 "MIDI Message Editor"), its control table
// D58E20 (MIDIMsgEdDlg_getDescriptor 0x4A8E10) and cmd_midiMessageEditor:
// the current sub-song's MIDI messages (SubSong::midiDumps, played by
// command 0x20) one at a time, edited in the HexEditClass view (HexEdit.h),
// loaded / saved as .ommsg, sent, or captured from MIDI in.
//
// MED's window of its own is the docked "midi-messages" panel
// (app/ui/panels/midi-messages.slint): the dialog is Embed-ded; its byte
// view goes to the panel's GL area (slot MidiMessages), which takes the
// space below the controls as MED's onSize (0x4A7F40) gave it the client
// area less the margins (onInitDialog 0x4A7E90, dlgProc 0x4A7F80's
// WM_GETMINMAXINFO: the Slint layout).
#include "dialogs/settings/BoundDialog.h"
#include "dialogs/settings/HexEdit.h"
#include "dialogs/settings/MidiCombos.h"

#include "App.h"
#include "Commands.h"
#include "FileDialogs.h"
#include "dialogs/MessageBox.h"
#include "editor/Slots.h"
#include "generated/Dialogs.h"
#include "panels/Panels.h"
#include "ui/HostEvents.h"
#include "ui/Startup.h"

#include <med/AppState.h>
#include <med/Config.h>
#include <med/Host.h>
#include <med/MidiIn.h>
#include <med/MidiOut.h>
#include <med/MidiSysexMsg.h>
#include <med/Song.h>

#include <cstdio>

namespace settings {

class MIDIMsgEdDlg : public BoundDialog {
public:
    // 0x4A9BD0 (registered HexEditClass: HexEdit.cpp)
    MIDIMsgEdDlg();
    ~MIDIMsgEdDlg() override;

protected:
    void OnInit() override;

private:
    HexEdit_Int* hex_ = nullptr;
};

namespace {

med::SubSong* subSong()
{
    med::Song* s = med::app().curSong.get();
    return s ? s->curSubSong : nullptr;
}

HexEdit_Int* hexEdit()
{
    ui::Dialog* d = ui::OpenDialog(173);
    return d ? d->Custom<HexEdit_Int>(1471) : nullptr;
}

// 0x4A87F0 / 0x4A85A0: the message number, 1-based; out of range refused.
int32_t msgNumber(int, bool& ok)
{
    med::SubSong* ss = subSong();
    ok = ss && midiMsgEd_currentDump();
    return ok ? ss->curMidiDump + 1 : 0;
}
void setMsgNumber(int, int32_t v)
{
    med::SubSong* ss = subSong();
    if (!ss)
        return;
    if (v < 1 || v > int32_t(ss->midiDumps.size()))
        throw med::OptFuncInvalidValue();
    ss->setCurrentMidiMessage(unsigned(v - 1));
}

// 0x4A8600: "/ %ld" of the messages.
std::string msgCount(int, bool& ok)
{
    ok = true;
    med::SubSong* ss = subSong();
    char buf[32];
    std::snprintf(buf, sizeof buf, "/ %ld", long(ss ? ss->midiDumps.size() : 0));
    return buf;
}

// 0x4A7FE0 midiMsgEd_insertNewDump: a new 8-byte message at the current one.
void midiMsgEd_insertNewDump()
{
    if (med::SubSong* ss = subSong())
        ss->insertMidiMessage(std::make_unique<med::MidiDump>(8u), ss->curMidiDump);
}

// 0x4A8070 midiMsgEd_appendNewDump
void midiMsgEd_appendNewDump()
{
    if (med::SubSong* ss = subSong())
        ss->appendMidiMessage(std::make_unique<med::MidiDump>(8u));
}

// 0x4A8100 "Delete"
void deleteMsg()
{
    if (med::SubSong* ss = subSong())
        ss->deleteMidiMessage(unsigned(ss->curMidiDump));
}

// 0x4A89F0 "Clear Msg": zeros, the size kept.
void clearMsg()
{
    if (med::MidiDump* d = midiMsgEd_currentDump()) {
        med::midiSysexZeroData(*d);
        RefreshControl(1471);
    }
}

// 0x4A8850 / 0x4A88B0: the message's size, 1 .. 1 MB.
int32_t msgSize(int, bool& ok)
{
    const med::MidiDump* d = midiMsgEd_currentDump();
    ok = d != nullptr;
    return d ? int32_t(d->data.size()) : 0;
}
void setMsgSize(int, int32_t v)
{
    med::MidiDump* d = midiMsgEd_currentDump();
    if (!d)
        return;
    if (uint32_t(v - 1) > 0xFFFFF)
        throw med::OptFuncInvalidValue();
    d->resize(uint32_t(v));
    RefreshControl(1471);
}

// 0x4A8940 / 0x4A89A0: the message's name (19 chars).
std::string msgName(int, bool& ok)
{
    const med::MidiDump* d = midiMsgEd_currentDump();
    ok = d != nullptr;
    return d ? d->name : std::string();
}
void setMsgName(int, const std::string& v)
{
    if (med::MidiDump* d = midiMsgEd_currentDump())
        med::midiSysexSetName(*d, v);
}

// 0x4A8650 midiMsgEd_loadDump: FileReq (string 218, "ommsg"); with messages
// already there, asks (640) whether to insert it at the current one (Yes)
// or append it (No).
void midiMsgEd_loadDump()
{
    if (!med::app().curSong)
        return;
    files::Open({{med::loadStr(218), "ommsg;syx"}, {"All files", "*"}}, [](const std::string& path) {
        auto dump = std::make_shared<std::unique_ptr<med::MidiDump>>(std::make_unique<med::MidiDump>());
        try {
            (*dump)->loadFromFile(path);
        } catch (const std::exception& e) {
            ReportError(e);
            return;
        }
        med::SubSong* ss = subSong();
        if (!ss)
            return;
        if (ss->midiDumps.empty()) {
            ss->appendMidiMessage(std::move(*dump));
            return;
        }
        ui::MessageBox(med::loadStr(640), med::loadStr(284), ui::MB_YESNOCANCEL | ui::MB_ICONQUESTION,
                       [dump](int r) {
                           med::SubSong* ss = subSong();
                           if (!ss || !*dump)
                               return;
                           if (r == ui::IDYES)
                               ss->insertMidiDumpAtCurrent(std::move(*dump));
                           else if (r == ui::IDNO)
                               ss->appendMidiMessage(std::move(*dump));
                       });
    });
}

// 0x4A8A60 midiMsgEd_saveDump: "<name>.ommsg" (string 219); MED's second
// file type (filter index 2) saved the raw bytes: here a ".syx" name does.
void midiMsgEd_saveDump()
{
    const med::MidiDump* d = midiMsgEd_currentDump();
    if (!d)
        return;
    // FileReq::setFileNameSanitized
    std::string name;
    for (char c : d->name)
        name += (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' ||
                 c == '>' || c == '|') ? '_' : c;
    if (!name.empty())
        name += ".ommsg";
    files::Save({{med::loadStr(219), "ommsg"}, {"System exclusive (raw)", "syx"}}, name, [](const std::string& path) {
        const med::MidiDump* d = midiMsgEd_currentDump();
        if (!d)
            return;
        const bool raw = path.size() > 4 && path.compare(path.size() - 4, 4, ".syx") == 0;
        try {
            d->saveToFile(path, raw);
        } catch (const std::exception& e) {
            ReportError(e);
        }
    });
}

// OctaMEDApp::setOption2612(1) 0x4B50C0: MIDI output on (menu 0x9D3B).
void midiOutOn()
{
    med::MidiOut& out = *med::app().midiOut;
    if (out.isEnabled())
        return;
    if (out.setEnabled(true))
        med::host().showStatusTimed(med::loadStr(297));
    commands::RefreshStates();
}

// 0x4A8B90 "Send": to the port of option 2708 through the sysex queue.
void sendMsg()
{
    const med::MidiDump* d = midiMsgEd_currentDump();
    if (!d)
        return;
    midiOutOn();
    med::MidiOut& out = *med::app().midiOut;
    const int slot = out.queueSysex(med::Config::getValue(med::cfg::MIDIMessageEditorOutputPort), *d);
    out.sysexSender.send(slot);
}

// OctaMEDApp::setOption23020(1): MIDI input on (MidiIn::setActive).
void midiInOn()
{
    try {
        med::app().midiIn->setActive(true);
    } catch (const std::exception& e) {
        ReportError(e);
    }
    commands::RefreshStates();
}

// 0x4A8C20 midiMsgEd_toggleRecord ("Capture" / "Stop", strings 653 / 654):
// capturing starts on an emptied message.
void midiMsgEd_toggleRecord()
{
    ui::Dialog* dlg = ui::OpenDialog(173);
    HexEdit_Int* hex = hexEdit();
    if (!dlg || !hex)
        return;
    if (dlg->Text(1470) == med::loadStr(653)) {
        med::MidiDump* d = midiMsgEd_currentDump();
        if (!d)
            return;
        med::midiSysexFreeData(*d);
        RefreshControl(1471);
        RefreshControl(1464);
        midiInOn();
        dlg->SetText(1470, med::loadStr(654));
        hex->SetCapture(true);
    } else {
        hex->SetCapture(false);
        dlg->SetText(1470, med::loadStr(653));
        RefreshControl(1471);
    }
}

// 0x4A8DB0: the byte view's value: whether there is a message.
int32_t viewValue(int, bool& ok)
{
    ok = midiMsgEd_currentDump() != nullptr;
    return 0;
}

// 0x4A8130: 0x500 to the view.
void showView(ui::Dialog& d, int id, int32_t)
{
    if (HexEdit_Int* h = d.Custom<HexEdit_Int>(id))
        h->Refresh();
}

std::vector<CtrlDesc> table()
{
    CtrlDesc number;
    number.id = 1457;
    number.type = Ctl::Unsigned;
    number.value = msgNumber;
    number.set = setMsgNumber;
    number.min = 0;
    number.max = 255;
    CtrlDesc count;
    count.id = 1463;
    count.type = Ctl::Text;
    count.text = msgCount;
    CtrlDesc size;
    size.id = 1464;
    size.type = Ctl::Unsigned;
    size.value = msgSize;
    size.set = setMsgSize;
    size.min = 0;
    size.max = 1048576;
    CtrlDesc name;
    name.id = 1465;
    name.type = Ctl::Text;
    name.text = msgName;
    name.setText = setMsgName;
    name.max = 19;
    CtrlDesc view;
    view.id = 1471;
    view.type = Ctl::Custom;
    view.value = viewValue;
    view.show = showView;
    return {
        number, SpinOf(1459),
        count,
        Button(1460, midiMsgEd_insertNewDump),
        Button(1461, midiMsgEd_appendNewDump),
        Button(1462, deleteMsg),
        Button(1468, clearMsg),
        size,
        name,
        Button(1466, midiMsgEd_loadDump),
        Button(1467, midiMsgEd_saveDump),
        Button(1469, sendMsg),
        Button(1470, midiMsgEd_toggleRecord),
        CfgCombo(1433, med::cfg::MIDIMessageEditorOutputPort, fillMidiPortCombo),
        CfgCheck(1441, med::cfg::MIDIMessageEditorAutoTerminateCapture),
        view,
    };
}

int hexIndex()
{
    const generated::DialogTemplate* t = generated::FindDialog(173);
    for (size_t i = 0; t && i < t->count; i++)
        if (t->controls[i] == 1471)
            return int(i);
    return -1;
}

} // namespace

MIDIMsgEdDlg::MIDIMsgEdDlg() : BoundDialog(173, table()) {}

// 0x4A9C50 (MDialog's destructor): the byte view leaves the panel's slot.
MIDIMsgEdDlg::~MIDIMsgEdDlg()
{
    if (hex_)
        TheApp().editors.Detach(editor::slot::MidiMessages, hex_);
}

void MIDIMsgEdDlg::OnInit()
{
    // the byte view leaves the dialog's fixed area for the panel's
    hex_ = Custom<HexEdit_Int>(1471);
    const int index = hexIndex();
    if (hex_ && index >= 0) {
        ShowControl(1471, false);
        TheApp().editors.Detach(generated::CustomSlot(173, index), hex_);
        TheApp().editors.Attach(editor::slot::MidiMessages, hex_, panels::Name(panels::Id::MidiMessages));
    }
    BoundDialog::OnInit();
}

// 0x4485B0 cmd_midiMessageEditor: the editor's window (the panel) shown.
void cmd_midiMessageEditor()
{
    panels::Show(panels::Id::MidiMessages, true);
}

MED_UI_STARTUP(60)
{
    commands::Register(40046, {cmd_midiMessageEditor, nullptr,
                               [] { return panels::Shown(panels::Id::MidiMessages); }});
    // the panel opening / closing is the dialog's creation / destruction
    panels::OnShown(panels::Id::MidiMessages, [](bool shown) {
        ui::Dialog* open = ui::OpenDialog(173);
        if (shown && !open) {
            ui::Dialog::Embed(std::make_unique<MIDIMsgEdDlg>());
        } else if (!shown && open) {
            open->End(ui::IDCANCEL);
        }
    });
    // a new song or sub-song: the editor shows its messages
    ui::OnMainMsg(med::MainMsg::SongChanged, [](uintptr_t, intptr_t) {
        if (auto* d = ui::OpenDialogAs<MIDIMsgEdDlg>(173))
            d->RefreshAllCtrls();
    });
}

} // namespace settings
