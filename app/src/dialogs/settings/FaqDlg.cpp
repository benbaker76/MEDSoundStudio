// The FAQ dialog (DIALOG 197 "FAQ (Frequently Asked Questions)"; vftable
// B5DB10, ctor inlined at 0x457726) and its control table D52418 (symbols:
// DisplaySettingsDlg::getControlTable 0x457760). Nothing in MED 2.x opens it
// any more (the Help menu's FAQ opens htm\faq.chm, cmd_helpFaq); kept with
// its table for whoever shows it.
#include "dialogs/settings/BoundDialog.h"

#include <SDL3/SDL.h>

namespace settings {

class FaqDlg : public BoundDialog {
public:
    FaqDlg();
};

namespace {

// 0x457740: ShellExecute("open", "http://www.medsoundstudio.co.uk/").
void openWebSite()
{
    SDL_OpenURL("http://www.medsoundstudio.co.uk/");
}

} // namespace

FaqDlg::FaqDlg() : BoundDialog(197, {Button(1517, openWebSite)}) {}

} // namespace settings
