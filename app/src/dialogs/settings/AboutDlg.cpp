// AboutDlg (DIALOG 113 "About MED Soundstudio For Windows") and cmd_about.
// It has no control table (vftable +44 is MDialog's default).
#include "dialogs/Dialog.h"

#include "Commands.h"
#include "ui/Startup.h"

#include <med/AppState.h>

namespace settings {

class AboutDlg : public ui::Dialog {
public:
    // 0x453330
    AboutDlg() : ui::Dialog(113) {}

protected:
    // 0x453360: the version (g_app+1604) into 1000. MED then showed the
    // Armadillo registration (ALTUSERNAME / USERKEY environment variables,
    // "UNREGISTERED" string 684) in 1004 / 1002: the licensing is dropped.
    // The port's dedication takes the owner's line (1004, centred under the
    // logo), its "REGISTERED USER" caption (the template's 5th control) hidden.
    void OnInit() override
    {
        SetText(1000, med::app().versionStr);
        ShowControlAt(4, false);
        SetText(1004, "Dedicated to Ray Burt-Frost");
    }
};

// 0x448030 cmd_about
void cmd_about()
{
    if (ui::OpenDialog(113))
        return;
    auto dlg = std::make_unique<AboutDlg>();
    dlg->SetModal(false);
    ui::Dialog::Show(std::move(dlg));
}

MED_UI_STARTUP(60)
{
    commands::Register(40053, {cmd_about});
}

} // namespace settings
