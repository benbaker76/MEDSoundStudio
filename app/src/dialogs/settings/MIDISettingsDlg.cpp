// MIDISettingsDlg (DIALOG 171 "MIDI settings"), its control table D543F8
// (getDlgInfo 0x4729E0) and cmd_midiSettings. The options' own callbacks
// (port checks, running status, active sensing, sync) are libmed's
// (med/MidiOut.h); OK reopens the MIDI input so a new input or thru port
// takes effect.
#include "dialogs/settings/BoundDialog.h"
#include "dialogs/settings/MidiCombos.h"

#include "Commands.h"
#include "mainwin/OctaMEDApp.h"
#include "ui/Startup.h"

#include <med/AppState.h>
#include <med/Config.h>
#include <med/Host.h>
#include <med/MidiIn.h>
#include <med/MidiOut.h>

namespace settings {

class MIDISettingsDlg : public BoundDialog {
public:
    // 0x472950
    MIDISettingsDlg();

protected:
    // vftable +4 (symbols: MidiOutManager::resetBothPorts 0x4729F0).
    void OnOK() override;
};

void fillMidiPortCombo(ui::Dialog& d, int id)
{
    std::vector<std::string> items;
    for (int i = 0; i < med::MidiOut::NumPorts; i++)
        items.push_back(med::app().midiOut->getPortDeviceName(i));
    d.SetItems(id, items);
}

void fillMidiInCombo(ui::Dialog& d, int id)
{
    const med::MidiIn& in = *med::app().midiIn;
    std::vector<std::string> items;
    for (unsigned i = 0; i < in.numDevices(); i++)
        items.push_back(in.deviceName(int(i)));
    d.SetItems(id, items);
}

namespace {

// 0x472980: MIDI sync modes (strings 399..401).
void fillSyncCombo(ui::Dialog& d, int id)
{
    d.SetItems(id, {med::loadStr(399), med::loadStr(400), med::loadStr(401)});
}

std::vector<CtrlDesc> table()
{
    return {
        CfgCombo(1432, med::cfg::MIDISettingsGMPort, fillMidiPortCombo),
        CfgCombo(1437, med::cfg::MIDISettingsOldPort, fillMidiPortCombo),
        CfgCombo(1450, med::cfg::MIDISettingsInputPort, fillMidiInCombo),
        CfgCheck(1472, med::cfg::MIDISettingsThru),
        CfgCombo(1452, med::cfg::MIDISettingsThruPort, fillMidiPortCombo),
        CfgCheck(1440, med::cfg::MIDISettingsRunningStatus),
        CfgCheck(1446, med::cfg::MIDISettingsActiveSensing),
        CfgCheck(1454, med::cfg::MIDISettingsKillNotesByAllNotesOff),
        CfgCheck(1458, med::cfg::MIDISettingsAutomaticGMSystemOn),
        CfgCombo(1456, med::cfg::MIDISettingsSendSync, fillSyncCombo),
        CfgCheck(3001, med::cfg::MIDISettingsFollowClock),   // the port's
        CfgCheck(1448, med::cfg::MIDISettingsSetInstrumentNameToPatchName),
    };
}

} // namespace

MIDISettingsDlg::MIDISettingsDlg() : BoundDialog(171, table()) {}

void MIDISettingsDlg::OnOK()
{
    try {
        med::midiReopenInput();
        mainwin::OctaMEDApp::openInputForClock(false);   // the port's
    } catch (const std::exception& e) {
        ReportError(e);
    }
}

// 0x448E80 cmd_midiSettings
void cmd_midiSettings()
{
    ShowModeless<MIDISettingsDlg>(171);
}

MED_UI_STARTUP(60)
{
    commands::Register(40254, {cmd_midiSettings});
}

} // namespace settings
