// PlaybackSettingsDlg (DIALOG 116 "Playback settings"), its control table
// D50C58 (the getControlTable at vftable +44 is the folded 0x454BA0) and
// cmd_playbackSettings.
//
// The audio devices are SDL's: MED listed its DirectSound and ASIO drivers
// (g_app+0xA00 entries of 28 bytes, "DirectX: %s" / "ASIO: %s"); the list
// here is "SDL: <device>", the default device first. Option 1506 keeps the
// chosen index as MED's did.
#include "dialogs/settings/BoundDialog.h"

#include "App.h"
#include "Commands.h"
#include "ui/Startup.h"

#include <med/Config.h>
#include <med/Host.h>

namespace settings {

class PlaybackSettingsDlg : public BoundDialog {
public:
    // 0x454900
    PlaybackSettingsDlg();
};

namespace {

// 0x454930: the output devices into the combo box.
void fillDeviceCombo(ui::Dialog& d, int id)
{
    std::vector<std::string> items{"SDL: Default"};
    for (const std::string& name : audio::AudioDevice::DeviceNames())
        items.push_back("SDL: " + name);
    d.SetItems(id, items);
}

// 0x454A10: clipping modes (strings 343, 344).
void fillClippingCombo(ui::Dialog& d, int id)
{
    d.SetItems(id, {med::loadStr(343), med::loadStr(344)});
}

// 0x4549B0: thread priorities (strings 345..347).
void fillPriorityCombo(ui::Dialog& d, int id)
{
    d.SetItems(id, {med::loadStr(345), med::loadStr(346), med::loadStr(347)});
}

// 0x454A50: audio focus modes (strings 348..350).
void fillFocusCombo(ui::Dialog& d, int id)
{
    d.SetItems(id, {med::loadStr(348), med::loadStr(349), med::loadStr(350)});
}

// 0x454AB0 "Audio Properties": MED opened the Windows sound control panel
// (mmsys.cpl) for a DirectSound device, the driver's control panel for an
// ASIO one. Neither exists here.
void audioProperties()
{
    med::host().showStatusTimed("Audio Properties: not available (SDL audio)");
}

std::vector<CtrlDesc> table()
{
    return {
        CfgRadio(1040, med::cfg::PlaybackFrequency), RadioMember(1041), RadioMember(1043), RadioMember(1539),
        CfgRadio(1045, med::cfg::PlaybackResolution), RadioMember(1047),
        CfgCombo(1048, med::cfg::PlaybackAudioDevice, fillDeviceCombo),
        CfgCheck(1054, med::cfg::PlaybackSmoothing),
        CfgCheck(1299, med::cfg::PlaybackFull16BitSampleVolume),
        CfgCombo(1298, med::cfg::PlaybackClippingMode, fillClippingCombo),
        CfgSigned(1049, med::cfg::PlaybackBufferSize),
        CfgSigned(1050, med::cfg::PlaybackFillSizeSolid),
        CfgSigned(1051, med::cfg::PlaybackFillSizeResponsive),
        CfgSigned(1053, med::cfg::PlaybackUpdateInterval),
        CfgSigned(1056, med::cfg::PlaybackInitialFillSize), SpinOf(1403),
        CfgCombo(1404, med::cfg::PlaybackPriority, fillPriorityCombo),
        CfgCheck(1405, med::cfg::PlaybackSwitchToSolidModeWhenInactive),
        CfgCombo(1434, med::cfg::PlaybackAudioFocusMode, fillFocusCombo),
        Button(1540, audioProperties),
    };
}

} // namespace

PlaybackSettingsDlg::PlaybackSettingsDlg() : BoundDialog(116, table()) {}

// 0x4493E0 cmd_playbackSettings: modeless, brought up again if open.
void cmd_playbackSettings()
{
    ShowModeless<PlaybackSettingsDlg>(116);
}

MED_UI_STARTUP(60)
{
    commands::Register(40054, {cmd_playbackSettings});
}

} // namespace settings
