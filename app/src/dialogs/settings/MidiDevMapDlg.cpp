// MidiDevMapDlg (DIALOG 183 "Midi Port Mapping"), its control table D52098
// (symbols: MiscOptsDlg::getControlTable 0x456E20, at MidiDevMapDlg's
// vftable +44) and cmd_midiDevMap: which MIDI out device each of the 256
// ports goes to (MidiOut::portMap, saved as MED.cfg's "MIDI Remap").
#include "dialogs/settings/BoundDialog.h"
#include "dialogs/settings/MidiCombos.h"

#include "Commands.h"
#include "ui/Startup.h"

#include <med/AppState.h>
#include <med/Host.h>
#include <med/MidiOut.h>

namespace settings {

class MidiDevMapDlg : public BoundDialog {
public:
    // 0x456C00
    MidiDevMapDlg();

    // 0x456C80 (symbols: setMapping): the selected port (list 1489) to
    // device devIndex - 1 (combo 1438: 0 "Unassigned", then the devices),
    // and its line in the list again.
    static void setMapping(int, int32_t devIndex);
    // 0x456D90 fillList: the 256 ports' device names.
    static void fillList(ui::Dialog& d, int id);
};

namespace {

std::vector<std::string> portNames()
{
    std::vector<std::string> v;
    for (int i = 0; i < med::MidiOut::NumPorts; i++)
        v.push_back(med::app().midiOut->getPortDeviceName(i));
    return v;
}

MidiDevMapDlg* openDlg()
{
    return ui::OpenDialogAs<MidiDevMapDlg>(183);
}

// 0x456DD0: the list's value (always the first line).
int32_t listValue(int, bool& ok)
{
    ok = true;
    return 0;
}

// 0x456DE0: a port picked: the combo box shows its device.
void portSelected(int, int32_t port)
{
    MidiDevMapDlg* d = openDlg();
    if (!d || port < 0 || port >= med::MidiOut::NumPorts)
        return;
    d->SetCurSel(1438, med::app().midiOut->portMap[size_t(port)] + 1);
}

// 0x456C30: the combo box's value, the list's selection + 1 (MED's: not
// the port's device); nothing while no port is selected.
int32_t comboValue(int, bool& ok)
{
    MidiDevMapDlg* d = openDlg();
    const int sel = d ? d->CurSel(1489) : -1;
    if (sel == -1) {
        ok = false;
        return 0;
    }
    ok = true;
    return sel + 1;
}

std::vector<CtrlDesc> table()
{
    CtrlDesc list;
    list.id = 1489;
    list.type = Ctl::List;
    list.value = listValue;
    list.set = portSelected;
    list.init = MidiDevMapDlg::fillList;
    CtrlDesc combo;
    combo.id = 1438;
    combo.type = Ctl::Combo;
    combo.value = comboValue;
    combo.set = MidiDevMapDlg::setMapping;
    combo.init = fillMidiOutCombo;
    return {list, combo};
}

} // namespace

// 0x456D20 fillMidiOutCombo: "Unassigned" (string 652), then the devices.
void fillMidiOutCombo(ui::Dialog& d, int id)
{
    const med::MidiOut& out = *med::app().midiOut;
    std::vector<std::string> items{med::loadStr(652)};
    for (unsigned i = 0; i < out.numDevs; i++)
        items.push_back(out.deviceNames[i]);
    d.SetItems(id, items);
}

MidiDevMapDlg::MidiDevMapDlg() : BoundDialog(183, table()) {}

void MidiDevMapDlg::fillList(ui::Dialog& d, int id)
{
    d.SetItems(id, portNames());
}

void MidiDevMapDlg::setMapping(int, int32_t devIndex)
{
    MidiDevMapDlg* d = openDlg();
    if (!d)
        return;
    const unsigned port = unsigned(d->CurSel(1489));
    if (port > 0x100)
        return;
    med::app().midiOut->mapPort(int(port), unsigned(devIndex - 1));
    // LB_DELETESTRING / LB_INSERTSTRING of the port's line, LB_SETCURSEL
    fillList(*d, 1489);
    d->SetCurSel(1489, int(port));
}

// 0x448F00 cmd_midiDevMap
void cmd_midiDevMap()
{
    ShowModeless<MidiDevMapDlg>(183);
}

MED_UI_STARTUP(60)
{
    commands::Register(40267, {cmd_midiDevMap});
}

} // namespace settings
