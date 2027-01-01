// Help > Credits & Thanks (40298; GUI > Registration Status had it too).
// MED opened htm\credits.chm (cmd_helpCredits 0x44A910), a Windows help
// file; the port shows the same credits in the window (app/ui/credits.slint),
// with the dedication to Ray Burt-Frost.
#include "App.h"
#include "Commands.h"
#include "ui/Startup.h"
#include <SDL3/SDL.h>

namespace mainwin {

MED_UI_STARTUP(61)
{
    const CreditsUi& g = (*TheApp().ui)->global<CreditsUi>();
    g.on_closed([] {
        (*TheApp().ui)->global<CreditsUi>().set_shown(false);
        TheApp().dirty = true;
    });
    g.on_open_slint([] { SDL_OpenURL("https://slint.dev/"); });
    commands::Register(40298, {[] {
        (*TheApp().ui)->global<CreditsUi>().set_shown(true);
        TheApp().dirty = true;
    }});
}

} // namespace mainwin
