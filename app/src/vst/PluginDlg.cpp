// PluginDlg (DIALOG 195, "Record via Plugin..."): MED's dialog for
// rendering the song through a WinAmp output plug-in (out_*.dll in the
// "PluginDir" folder; the "MP3 Saving Disabled in Trial" caption is the
// trial build's). WinAmp's output plug-ins are Win32 DLLs driven by
// audio.backend's WinampOutput, which the port replaced with SDL audio
// (docs/PLAN.md), so the dialog itself is not ported (tools/gen_dialogs.py
// drops 195): the command keeps PluginDlg's set-up of the plug-in folder
// and says why there is nothing to choose.
#include "Commands.h"
#include "dialogs/MessageBox.h"
#include "ui/Startup.h"

#include <med/ConfigSetting.h>
#include <med/Paths.h>

#include <filesystem>
#include <string>
#include <variant>

namespace vst {

namespace {

// 0x459CC0 PluginDlg::PluginDlg (MDialog 195, modal): "PluginDir" still
// "<unset>" becomes <program folder>\plugins, saved; MED then copied it
// into the folder chooser's buffer (g_browseFolderPath).
void PluginDlgSetup()
{
    const med::ConfigSetting& dir = med::g_cfgPluginDir;
    if (std::holds_alternative<std::string>(dir.value) && dir.getString() == "<unset>") {
        std::string path = med::getExecutableDir().string();
        if (!path.empty() && path.back() != '/' && path.back() != '\\')
            path += std::filesystem::path::preferred_separator;
        med::g_cfgPluginDir.set(path + "plugins");
    }
}

// 0x449BB0 cmd_pluginDialog: PluginDlg on the stack, run, destroyed.
void cmd_pluginDialog()
{
    PluginDlgSetup();
    ui::MessageBox("Recording through WinAmp output plugins is not available in this version.\n"
                   "Plugin folder: " + med::g_cfgPluginDir.toString(),
                   "Plugin", ui::MB_OK | ui::MB_ICONINFORMATION);
}

} // namespace

MED_UI_STARTUP(60)
{
    commands::Register(40283, {[] { cmd_pluginDialog(); }});   // OctaMEDWin's case 0x9D5B
}

} // namespace vst
