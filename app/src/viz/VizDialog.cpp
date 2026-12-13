// Settings > Visualizations (command 41010, a port addition): the dialog in
// app/ui/visualizations.slint. Changes apply as they are made; OK keeps
// and saves them, Cancel / Esc / the close box restore what was there.
#include "viz/VizSettings.h"

#include "App.h"
#include "Commands.h"
#include "ui/HostEvents.h"
#include "ui/Startup.h"

namespace viz {

namespace {

Settings g_before;

const VizUi& G() { return (*TheApp().ui)->global<VizUi>(); }

void ToUi(const Settings& s)
{
    const VizUi& g = G();
    g.set_spectrum(s.spectrum);
    g.set_vu(s.vu);
    g.set_scopes(s.scopes);
    g.set_opacity(s.opacity);
    g.set_height(s.height);
    g.set_colours(s.colours);
    g.set_text_effect(s.textEffect);
    g.set_text_glow(s.textGlow);
    g.set_text_glow_width(s.textGlowWidth);
    g.set_text_glow_stroke(s.textGlowStroke);
    g.set_rainbow_speed(s.rainbowSpeed);
}

void FromUi(Settings& s)
{
    const VizUi& g = G();
    s.spectrum = g.get_spectrum();
    s.vu = g.get_vu();
    s.scopes = g.get_scopes();
    s.opacity = g.get_opacity();
    s.height = g.get_height();
    s.colours = g.get_colours();
    s.textEffect = g.get_text_effect();
    s.textGlow = g.get_text_glow();
    s.textGlowWidth = g.get_text_glow_width();
    s.textGlowStroke = g.get_text_glow_stroke();
    s.rainbowSpeed = g.get_rainbow_speed();
}

// The scopes change the track headers' height: the tracker lays out again
// (MED's 0x8111 re-apply of its display settings).
void Relayout(bool scopesBefore)
{
    if (Current().scopes != scopesBefore)
        if (auto& f = ui::Tracker().reapplySettings)
            f();
}

} // namespace

MED_UI_STARTUP(60)
{
    const VizUi& g = G();
    g.on_changed([] {
        const bool scopes = Current().scopes;
        FromUi(Current());
        Relayout(scopes);
        TheApp().dirty = true;
    });
    g.on_accepted([] {
        FromUi(Current());
        Save();
        G().set_shown(false);
        TheApp().dirty = true;
    });
    g.on_cancelled([] {
        const bool scopes = Current().scopes;
        Current() = g_before;
        Relayout(scopes);
        G().set_shown(false);
        TheApp().dirty = true;
    });
    commands::Register(41010, {[] {
        g_before = Current();
        ToUi(Current());
        G().set_shown(true);
        TheApp().dirty = true;
    }});
}

} // namespace viz
