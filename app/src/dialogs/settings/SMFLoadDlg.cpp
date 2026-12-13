// SMFLoadDlg (DIALOG 178 "MIDI File Load settings"), its control table
// D57D88 (SMFLoadDlg_getDescriptor 0x4A2180) and cmd_loadSmf: the options
// io.formats' MIDI file loader reads (2900..2913).
//
// MED's table has no entry for the "Don't Intermix Type 1 Tracks" check box
// (1444, option 2912): it did nothing in the dialog. Kept so.
#include "dialogs/settings/BoundDialog.h"

#include "Commands.h"
#include "ui/Startup.h"

#include <med/Config.h>

namespace settings {

class SMFLoadDlg : public BoundDialog {
public:
    // 0x4A2150
    SMFLoadDlg();
};

namespace {

std::vector<CtrlDesc> table()
{
    using namespace med::cfg;
    return {
        CfgSigned(1475, MIDIFileLoadSettingsMaxTracks), SpinOf(1476),
        CfgSigned(1477, MIDIFileLoadSettingsLinesBlock), SpinOf(1478),
        CfgSigned(1479, MIDIFileLoadSettingsOffsetAdjust), SpinOf(1480),
        CfgSigned(1502, MIDIFileLoadSettingsResolution), SpinOf(1503),
        CfgSigned(1481, MIDIFileLoadSettingsTempoPage), SpinOf(1482),
        CfgSigned(1484, MIDIFileLoadSettingsNoteVelocityPage), SpinOf(1486),
        CfgSigned(1487, MIDIFileLoadSettingsPresetPage), SpinOf(1488),
        CfgSigned(1497, MIDIFileLoadSettingsPitchBendPage), SpinOf(1499),
        CfgSigned(1504, MIDIFileLoadSettingsOtherCtrlPage), SpinOf(1505),
        CfgSigned(1490, MIDIFileLoadSettingsModWheelPage), SpinOf(1491),
        CfgSigned(1492, MIDIFileLoadSettingsPanPage), SpinOf(1494),
        CfgSigned(1495, MIDIFileLoadSettingsChannelVolPage), SpinOf(1496),
        CfgSigned(1500, MIDIFileLoadSettingsChAftertouchPage), SpinOf(1501),
    };
}

} // namespace

SMFLoadDlg::SMFLoadDlg() : BoundDialog(178, table()) {}

// 0x448F80 cmd_loadSmf
void cmd_loadSmf()
{
    ShowModeless<SMFLoadDlg>(178);
}

MED_UI_STARTUP(60)
{
    commands::Register(40260, {cmd_loadSmf});
}

} // namespace settings
