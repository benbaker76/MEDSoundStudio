// MiscOptsDlg (DIALOG 156 "Miscellaneous settings"), its control table
// D52130 (symbols: OtherOptsDlg::getControlTable_457000, 0x457000, at
// MiscOptsDlg's vftable +44) and cmd_miscOptions.
//
// The default folders are io.config's (med::defaultModuleDir /
// defaultInstrumentDir, MED's DC4C30 / DC4A20, saved in MED.cfg). MED also
// copied a new folder into the module / instrument file requesters' folder
// (SongFileState DC5608+345 / DC5A88+345); the program's file dialogs are
// SDL's, which start where the system says.
#include "dialogs/settings/BoundDialog.h"

#include "App.h"
#include "Commands.h"
#include "ui/Startup.h"

#include <med/Config.h>
#include <med/Host.h>

#include <SDL3/SDL.h>

namespace settings {

class MiscOptsDlg : public BoundDialog {
public:
    // 0x456E30
    MiscOptsDlg();

    // 0x456E60 / 0x456EC0 (symbols: getPathBuf1 / getPathBuf2): the folders.
    static std::string getPathBuf1(int, bool& ok);
    static std::string getPathBuf2(int, bool& ok);
};

namespace {

// FolderReq::browse 0x461C50 (SHBrowseForFolder, title string 214), on
// SDL's folder chooser; the answer comes on the UI thread.
void browseFolder(std::function<void(const std::string&)> done)
{
    auto* fn = new std::function<void(const std::string&)>(std::move(done));
    SDL_ShowOpenFolderDialog(
        [](void* user, const char* const* list, int) {
            std::unique_ptr<std::function<void(const std::string&)>> f(
                static_cast<std::function<void(const std::string&)>*>(user));
            if (!list || !list[0])
                return;
            std::string path = list[0];
            auto cb = std::move(*f);
            slint::invoke_from_event_loop([cb, path] { cb(path); });
        },
        fn, TheApp().window, nullptr, false);
}

// 0x456E70 / 0x456ED0: the edited folder (at most 260 chars).
void setModuleDir(int, const std::string& v)
{
    med::defaultModuleDir() = v.substr(0, 259);
}
void setInstrumentDir(int, const std::string& v)
{
    med::defaultInstrumentDir() = v.substr(0, 259);
}

// 0x456F20 / 0x456F90 "Browse...": FolderReq::browse, the folder taken,
// the edit refreshed (1360 / 1361).
void browseModuleDir()
{
    browseFolder([](const std::string& path) {
        med::defaultModuleDir() = path.substr(0, 259);
        RefreshControl(1360);
    });
}
void browseInstrumentDir()
{
    browseFolder([](const std::string& path) {
        med::defaultInstrumentDir() = path.substr(0, 259);
        RefreshControl(1361);
    });
}

std::vector<CtrlDesc> table()
{
    CtrlDesc modules;
    modules.id = 1360;
    modules.type = Ctl::Text;
    modules.text = MiscOptsDlg::getPathBuf1;
    modules.setText = setModuleDir;
    modules.max = 260;
    CtrlDesc instruments = modules;
    instruments.id = 1361;
    instruments.text = MiscOptsDlg::getPathBuf2;
    instruments.setText = setInstrumentDir;
    return {
        modules,
        Button(1362, browseModuleDir),
        instruments,
        Button(1363, browseInstrumentDir),
        CfgCheck(1364, med::cfg::MiscOptionsWarnBeforeOverwritingFiles),
        CfgCheck(1365, med::cfg::MiscOptionsLoadInstrumentsFromMainWindow),
        CfgCheck(1402, med::cfg::MiscOptionsFreezeScrollingWhenInactive),
        CfgCheck(1442, med::cfg::MiscOptionsSplashWindowDuringStart),
    };
}

} // namespace

MiscOptsDlg::MiscOptsDlg() : BoundDialog(156, table()) {}

std::string MiscOptsDlg::getPathBuf1(int, bool& ok)
{
    ok = true;
    return med::defaultModuleDir();
}

std::string MiscOptsDlg::getPathBuf2(int, bool& ok)
{
    ok = true;
    return med::defaultInstrumentDir();
}

// 0x449640 cmd_miscOptions
void cmd_miscOptions()
{
    ShowModeless<MiscOptsDlg>(156);
}

MED_UI_STARTUP(60)
{
    commands::Register(40074, {cmd_miscOptions});
}

} // namespace settings
