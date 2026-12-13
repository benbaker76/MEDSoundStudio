// The credits dialog (DIALOG 205 "Credits & Thanks"; vftable B5DB6C, ctor
// inlined at 0x457786) and its control table D52488 (symbols:
// LangDlg::getControlTable 0x4577C0). Nothing in MED 2.x opens it any more
// (Help > Credits & Thanks opens htm\credits.chm, cmd_helpCredits); kept with
// its table for whoever shows it.
#include "dialogs/settings/BoundDialog.h"

#include <SDL3/SDL.h>

namespace settings {

class CreditsDlg : public BoundDialog {
public:
    CreditsDlg();
};

namespace {

// 0x4577A0: ShellExecute("open", "http://www.medsoundstudio.co.uk/thanks.htm").
void openThanks()
{
    SDL_OpenURL("http://www.medsoundstudio.co.uk/thanks.htm");
}

} // namespace

CreditsDlg::CreditsDlg() : BoundDialog(205, {Button(1533, openThanks)}) {}

} // namespace settings
