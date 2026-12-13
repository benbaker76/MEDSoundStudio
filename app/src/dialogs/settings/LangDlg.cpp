// LangDlg (DIALOG 192 "GUI Languages"), its control table D524F0
// (Dlg::getControlTable_D524F0 0x457820) and cmd_language. The languages
// themselves are menu commands (40274 German, 40275 French ...); the dialog
// tells how to switch. Its one control, the hidden button 1511, opened the
// web site.
#include "dialogs/settings/BoundDialog.h"

#include "Commands.h"
#include "ui/Startup.h"

#include <SDL3/SDL.h>

namespace settings {

class LangDlg : public BoundDialog {
public:
    // 0x4577D0
    LangDlg();
};

namespace {

// 0x457800: ShellExecute("open", "http://www.medsoundstudio.co.uk/").
void openWebSite()
{
    SDL_OpenURL("http://www.medsoundstudio.co.uk/");
}

} // namespace

LangDlg::LangDlg() : BoundDialog(192, {Button(1511, openWebSite)}) {}

// 0x4492B0 cmd_language
void cmd_language()
{
    ShowModeless<LangDlg>(192);
}

MED_UI_STARTUP(60)
{
    commands::Register(40278, {cmd_language});
}

} // namespace settings
