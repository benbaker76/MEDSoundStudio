// MIDICfgDlg (DIALOG 124 "MIDI Patch Names setup"), its control table
// D545D8 (symbols: MIDIDlg::getDlgInfo 0x474480) and cmd_midiConfig: the
// patch name devices of med::PatchNames (app().patchNames): which MIDI out
// port and channels each answers on, its name list type, and for user
// defined lists the banks with their numbers, names and patch text.
//
// MED kept the patch text edit (1134) as tall as the dialog in WM_SIZE
// (onInitDialog 0x4722D0 / onSize 0x472370 / dlgProc 0x4723A0's
// WM_GETMINMAXINFO); the dialog keeps its resource size here.
#include "dialogs/settings/BoundDialog.h"
#include "dialogs/settings/MidiCombos.h"

#include "Commands.h"
#include "FileDialogs.h"
#include "dialogs/MessageBox.h"
#include "ui/Startup.h"

#include <med/AppState.h>
#include <med/Config.h>
#include <med/Host.h>
#include <med/MidiOut.h>
#include <med/PatchNames.h>

#include <cstdio>

namespace settings {

class MIDICfgDlg : public BoundDialog {
public:
    // 0x472260 (registered MIDIChannelsClass: MidiChannelsCtrl.cpp)
    MIDICfgDlg();
};

namespace {

med::PatchNames& names()
{
    return *med::app().patchNames;
}

// PatchNames' current device (MED's at_checked2 on +0 / +24), nullptr when
// there is none.
med::PatchDevice* device()
{
    med::PatchNames& p = names();
    if (p.currentDevice < 0 || size_t(p.currentDevice) >= p.devices.size())
        return nullptr;
    return p.devices[size_t(p.currentDevice)].get();
}

// The current device's current bank.
med::PatchBank* bank()
{
    med::PatchDevice* d = device();
    if (!d || d->currentBank < 0 || size_t(d->currentBank) >= d->banks.size())
        return nullptr;
    return d->banks[size_t(d->currentBank)].get();
}

void refreshDeviceFields()
{
    ReinitControl(0x46F);
    ReinitControl(0x416);
    ReinitControl(0x40F);
}

// 0x472E40: "Device %ld/%ld" (string 389): current + 1 of the count (0 / 0
// without devices).
std::string deviceCounter(int, bool& ok)
{
    ok = true;
    const size_t n = names().devices.size();
    char buf[20];
    std::snprintf(buf, sizeof buf, med::loadStr(389).c_str(), long(n ? names().currentDevice + 1 : 0), long(n));
    return buf;
}

// OctaMEDApp::getField2592: PatchNames::currentDevice.
int32_t currentDevice(int, bool& ok)
{
    ok = true;
    return names().currentDevice;
}

// 0x472E90: refuses an index past the devices, else setCurrentDevice.
void setCurrentDevice(int, int32_t v)
{
    if (v >= int32_t(names().devices.size()))
        throw med::OptFuncInvalidValue();
    names().setCurrentDevice(unsigned(v));
}

// 0x4723E0: UDM_SETRANGE 0..0x7FFF.
void deviceSpinRange(ui::Dialog& d, int id)
{
    d.SetRange(id, 0, 0x7FFF);
}

// 0x4738D0 / 0x473940: the device's name; a new one reinitialises and
// refreshes the instrument dialog's device combo (0x46F).
std::string deviceName(int, bool& ok)
{
    med::PatchDevice* d = device();
    ok = d != nullptr;
    return d ? d->name : std::string();
}
void setDeviceName(int, const std::string& v)
{
    med::PatchDevice* d = device();
    if (!d)
        return;
    d->name = v;
    ReinitControl(0x46F);
    RefreshControl(0x46F);
}

// 0x4724B0 / 0x4724D0 / 0x4724F0: Insert New / Append New / Delete.
void insertDevice()
{
    names().insertDevice(names().currentDevice);
}
void appendDevice()
{
    names().appendDevice();
}
void removeDevice()
{
    names().removeDevice(names().currentDevice);
}

// 0x472EE0 "Load...": FileReq (string 382, filter 16 "txt"); with devices
// in memory MED asked (388, Yes / No / Cancel) whether to replace them (Yes)
// or add to them (No).
void loadNames()
{
    files::Open({{med::loadStr(382), "txt"}, {"All files", "*"}}, [](const std::string& path) {
        auto load = [path](bool append) {
            try {
                names().load(path, append);
            } catch (const std::exception& e) {
                ReportError(e);
            }
            ReinitControl(0x46F);
            ReinitControl(0x416);
            ReinitControl(0x40F);
            names().setCurrentDevice(unsigned(names().currentDevice));
        };
        if (names().devices.empty()) {
            load(false);
            return;
        }
        ui::MessageBox(med::loadStr(388), med::loadStr(284), ui::MB_YESNOCANCEL | ui::MB_ICONQUESTION,
                       [load](int r) {
                           if (r == ui::IDYES)
                               load(false);
                           else if (r == ui::IDNO)
                               load(true);
                       });
    });
}

// 0x472510 "Save...": "PatchNames.txt", string 383, PatchNames::save.
void saveNames()
{
    files::Save({{med::loadStr(383), "txt"}}, "PatchNames.txt", [](const std::string& path) {
        try {
            names().save(path);
        } catch (const std::exception& e) {
            ReportError(e);
        }
    });
}

// 0x4739C0: the port whose device the patch device names; nothing if none.
int32_t devicePort(int, bool& ok)
{
    med::PatchDevice* d = device();
    const int port = d ? med::app().midiOut->findPortByDeviceName(d->portDeviceName) : -1;
    ok = port >= 0;
    return ok ? port : 0;
}

// 0x473A30: the device of the chosen port becomes the patch device's.
void setDevicePort(int, int32_t port)
{
    med::PatchDevice* d = device();
    if (!d)
        return;
    d->portDeviceName = med::app().midiOut->getPortDeviceName(port);
    refreshDeviceFields();
    RefreshControl(0x46F);
    RefreshControl(0x416);
}

// 0x473EA0: the channel mask (+28).
int32_t channelMask(int, bool& ok)
{
    med::PatchDevice* d = device();
    ok = d != nullptr;
    return d ? int32_t(d->channelMask) : 0;
}

// 0x472470 / 0x472490: 0x500 / 0x501 to the MIDIChannelsClass control.
void showChannels(ui::Dialog& d, int id, int32_t v)
{
    if (ui::CustomControl* c = d.CustomAt(id))
        c->Message(0x500, 0, intptr_t(v));
}
int32_t readChannels(ui::Dialog& d, int id)
{
    uint32_t v = 0;
    if (ui::CustomControl* c = d.CustomAt(id))
        c->Message(0x501, 0, reinterpret_cast<intptr_t>(&v));
    return int32_t(v);
}

// 0x473F10: a changed mask, the instrument dialog's fields again.
void setChannelMask(int, int32_t v)
{
    med::PatchDevice* d = device();
    if (!d || uint32_t(v) == d->channelMask)
        return;
    d->channelMask = uint32_t(v);
    ReinitControl(0x40F);
    ReinitControl(0x46F);
    RefreshControl(0x46F);
}

// 0x472400: the name list types (strings 377, 379, 380, 378: none, GM, XG,
// user defined, in PatchNameType's order).
void fillTypeCombo(ui::Dialog& d, int id)
{
    d.SetItems(id, {med::loadStr(377), med::loadStr(379), med::loadStr(380), med::loadStr(378)});
}

// 0x473B10: the device's name type (+60).
int32_t nameType(int, bool& ok)
{
    med::PatchDevice* d = device();
    ok = d != nullptr;
    return d ? int32_t(d->nameType) : 0;
}

// The end of 0x473B80: the type stored, the bank fields again.
void storeNameType(med::PatchDevice& d, int32_t type)
{
    d.nameType = med::PatchNameType(type);
    ReinitControl(0x416);
    RefreshControl(0x46E);
    ReinitControl(0x40F);
    RefreshControl(0x593);
    RefreshControl(0x594);
    RefreshControl(0x595);
}

// 0x473B80: to "User Defined", the banks start again with one default bank;
// from it, after asking (381, OK / Cancel), the banks go.
void setNameType(int, int32_t type)
{
    med::PatchDevice* d = device();
    if (!d)
        return;
    constexpr int32_t User = int32_t(med::PatchNameType::UserDefined);
    if (type == User) {
        if (d->nameType != med::PatchNameType::UserDefined) {
            d->banks.clear();
            d->appendBank(true);
        }
        storeNameType(*d, type);
        return;
    }
    if (d->nameType != med::PatchNameType::UserDefined) {
        storeNameType(*d, type);
        return;
    }
    ui::MessageBox(med::loadStr(381), med::loadStr(284), ui::MB_OKCANCEL | ui::MB_ICONQUESTION, [type](int r) {
        med::PatchDevice* d = device();
        if (r != ui::IDOK || !d) {
            // MED threw OptFuncInvalidValue: the combo box shows the old type
            RefreshControl(1133);
            return;
        }
        d->banks.clear();
        RefreshControl(0x596);
        RefreshControl(0x590);
        RefreshControl(0x5A9);
        RefreshControl(0x592);
        storeNameType(*d, type);
    });
    // until answered, the combo box shows the stored type
    RefreshControl(1133);
}

// 0x4740B0 / 0x474110: the current bank, 1-based.
int32_t bankIndex(int, bool& ok)
{
    med::PatchDevice* d = device();
    ok = d && !d->banks.empty();
    return ok ? d->currentBank + 1 : 0;
}
void setBankIndex(int, int32_t v)
{
    if (med::PatchDevice* d = device())
        d->setCurrentBank(v);
}

// 0x474050: "/ %ld" of the banks.
std::string bankCount(int, bool& ok)
{
    ok = true;
    med::PatchDevice* d = device();
    char buf[32];
    std::snprintf(buf, sizeof buf, "/ %ld", long(d ? d->banks.size() : 0));
    return buf;
}

// 0x474150: the bank's MIDI bank number.
int32_t bankNumber(int, bool& ok)
{
    med::PatchBank* b = bank();
    ok = b != nullptr;
    return b ? b->bankNumber : 0;
}
void setBankNumber(int, int32_t v)
{
    names().setCurrentBankNumber(v);
}

// 0x4742C0 / 0x474330: the bank's name.
std::string bankName(int, bool& ok)
{
    med::PatchBank* b = bank();
    ok = b != nullptr;
    return b ? b->name : std::string();
}
void setBankName(int, const std::string& v)
{
    med::PatchBank* b = bank();
    if (!b)
        return;
    b->name = v;
    ReinitControl(0x416);
}

// 0x473FD0: Ins / App / Del are for user-defined lists; Del keeps the last bank.
int32_t bankButtons(int key, bool& ok)
{
    med::PatchDevice* d = device();
    ok = d && d->nameType == med::PatchNameType::UserDefined && (key != 0x595 || d->banks.size() > 1);
    return 0;
}

// 0x4743C0 / 0x474400 / 0x474440 (-> 0x477D60): Ins / App / Del.
void insertBank()
{
    if (med::PatchDevice* d = device())
        d->insertBank();
}
void appendBank()
{
    if (med::PatchDevice* d = device())
        d->appendBank(true);
}

// 0x477D60 (PatchDevice, unnamed in symbols.json): deletes the current bank
// if there is more than one; the last bank becomes current.
void deleteBank()
{
    med::PatchDevice* d = device();
    if (!d || d->banks.size() <= 1)
        return;
    if (size_t(d->currentBank) < d->banks.size())
        d->banks.erase(d->banks.begin() + d->currentBank);
    d->currentBank = d->banks.empty() ? 0 : int32_t(d->banks.size()) - 1;
    ReinitControl(0x416);
    ReinitControl(0x40F);
    // DialogManager::refreshControls(g_patchHelpFields)
    for (int id : {1430, 1424, 1449, 1426, 1134, 1046, 1427, 1428, 1429})
        RefreshControl(id);
}

// 0x473D20: the bank's "NNN:name" lines; nothing while they are empty.
std::string patchText(int, bool& ok)
{
    med::PatchBank* b = bank();
    ok = b && !b->patchText.empty();
    return ok ? b->patchText : std::string();
}
void setPatchText(int, const std::string& v)
{
    names().setCurrentBankText(v);
}

std::vector<CtrlDesc> table()
{
    CtrlDesc counter;
    counter.id = 1130;
    counter.type = Ctl::Text;
    counter.text = deviceCounter;
    CtrlDesc spin;
    spin.id = 1131;
    spin.type = Ctl::SpinAlone;
    spin.value = currentDevice;
    spin.set = setCurrentDevice;
    spin.init = deviceSpinRange;
    CtrlDesc name;
    name.id = 1127;
    name.type = Ctl::Text;
    name.text = deviceName;
    name.setText = setDeviceName;
    name.max = 128;
    CtrlDesc port;
    port.id = 1132;
    port.type = Ctl::Combo;
    port.value = devicePort;
    port.set = setDevicePort;
    port.init = fillMidiPortCombo;
    CtrlDesc channels;
    channels.id = 1123;
    channels.type = Ctl::Custom;
    channels.value = channelMask;
    channels.show = showChannels;
    channels.read = readChannels;
    channels.set = setChannelMask;
    CtrlDesc type;
    type.id = 1133;
    type.type = Ctl::Combo;
    type.value = nameType;
    type.set = setNameType;
    type.init = fillTypeCombo;
    CtrlDesc bankNo;
    bankNo.id = 1424;
    bankNo.type = Ctl::Unsigned;
    bankNo.value = bankIndex;
    bankNo.set = setBankIndex;
    bankNo.min = 1;
    bankNo.max = 128;
    CtrlDesc banks;
    banks.id = 1430;
    banks.type = Ctl::Text;
    banks.text = bankCount;
    CtrlDesc midiBank;
    midiBank.id = 1449;
    midiBank.type = Ctl::MidiBank;
    midiBank.value = bankNumber;
    midiBank.set = setBankNumber;
    midiBank.min = 0;
    midiBank.max = 16384;
    CtrlDesc bankNm;
    bankNm.id = 1426;
    bankNm.type = Ctl::Text;
    bankNm.text = bankName;
    bankNm.setText = setBankName;
    bankNm.max = 128;
    CtrlDesc ins = Button(1427, insertBank);
    ins.value = bankButtons;
    CtrlDesc app = Button(1428, appendBank);
    app.value = bankButtons;
    CtrlDesc del = Button(1429, deleteBank);
    del.value = bankButtons;
    CtrlDesc text;
    text.id = 1134;
    text.type = Ctl::Text;
    text.text = patchText;
    text.setText = setPatchText;
    text.max = 16383;
    return {
        counter, spin, name,
        Button(1125, insertDevice), Button(1128, appendDevice), Button(1129, removeDevice),
        Button(1136, loadNames), Button(1137, saveNames),
        port, channels, type,
        bankNo, SpinOf(1425),
        banks,
        midiBank, SpinOf(1451),
        bankNm, ins, app, del,
        text,
    };
}

} // namespace

MIDICfgDlg::MIDICfgDlg() : BoundDialog(124, table()) {}

// 0x448E00 cmd_midiConfig
void cmd_midiConfig()
{
    ShowModeless<MIDICfgDlg>(124);
}

MED_UI_STARTUP(60)
{
    commands::Register(40115, {cmd_midiConfig});
}

} // namespace settings
