#include "ui/WindowTheme.h"

#include "App.h"
#include "Commands.h"
#include "platform/Web.h"
#include "ui/Startup.h"

#include <SDL3/SDL.h>

#include <fstream>
#include <string>

namespace ui {

namespace {

WindowTheme g_theme = WindowTheme::System;

std::string PrefsFile()
{
#ifdef __EMSCRIPTEN__
    return std::string(web::DataDir()) + "/window-theme.txt";
#else
    char* dir = SDL_GetPrefPath("RBF Software", "MED SoundStudio");
    std::string path = std::string(dir ? dir : "") + "window-theme.txt";
    SDL_free(dir);
    return path;
#endif
}

void Load()
{
    std::ifstream in(PrefsFile());
    std::string word;
    in >> word;
    g_theme = word == "light" ? WindowTheme::Light : word == "dark" ? WindowTheme::Dark : WindowTheme::System;
}

void Save()
{
    std::ofstream out(PrefsFile(), std::ios::trunc);
    out << (g_theme == WindowTheme::Light ? "light" : g_theme == WindowTheme::Dark ? "dark" : "system") << "\n";
#ifdef __EMSCRIPTEN__
    web::SyncFS();
#endif
}

// Vortex Tracker 3's palettes (ApplyWindowTheme): light is Windows 10/11's
// (WinForms with visual styles), dark is Windows 11's dark mode.
struct Palette {
    uint32_t face, window, text, disabledText, button, buttonBorder, hover, hoverBorder, pressed, pressedBorder,
        fieldBorder, highlight, etchDark, etchLight, infoBack, infoText, glyph, line, itemHover, itemSelected, header,
        frame, disabledBorder, menuBack, menuBorder, menuHover, menuHoverBorder, track, trackBack, thumb, thumbHover,
        arrow, link, stripeA, stripeB, accent, accentPressed;
    uint8_t shadow;
};
const Palette kLight = {
    0xF0F0F0, 0xFFFFFF, 0x000000, 0xA0A0A0, 0xE1E1E1, 0xADADAD, 0xE5F1FB, 0x0078D7, 0xCCE4F7, 0x005499,
    0x7A7A7A, 0x0078D7, 0xD5DFE5, 0xFFFFFF, 0xFFFFE1, 0x000000, 0x333333, 0xD9D9D9, 0xE5F3FF, 0xCCE8FF,
    0xF0F0F0, 0x828790, 0xBCBCBC, 0xF2F2F2, 0xA0A0A0, 0x91C9F7, 0x6CB2EC, 0xC4C4C4, 0xE7EAEA, 0xCDCDCD,
    0xA6A6A6, 0x606060, 0x0046D5, 0xEBEBEB, 0xE0E0E0, 0x0078D7, 0x005499, 0x40};
const Palette kDark = {
    0x202020, 0x2B2B2B, 0xF0F0F0, 0x7A7A7A, 0x2D2D2D, 0x4A4A4A, 0x343F4A, 0x4CC2FF, 0x2A4A66, 0x2A8BD4,
    0x6A6A6A, 0x0078D7, 0x3A3A3A, 0x2B2B2B, 0x2B2B2B, 0xE6E6E6, 0xD0D0D0, 0x3A3A3A, 0x2D3A46, 0x1F4E7A,
    0x2B2B2B, 0x5A5A5A, 0x444444, 0x2C2C2C, 0x454545, 0x3D4C5C, 0x4C6A88, 0x505050, 0x383838, 0x5A5A5A,
    0x7A7A7A, 0xA0A0A0, 0x6CB8FF, 0x262626, 0x2E2E2E, 0x4CC2FF, 0x2A8BD4, 0x80};

slint::Color C(uint32_t rgb)
{
    return slint::Color::from_rgb_uint8(uint8_t((rgb >> 16) & 0xFF), uint8_t((rgb >> 8) & 0xFF), uint8_t(rgb & 0xFF));
}

} // namespace

WindowTheme CurrentWindowTheme() { return g_theme; }

bool WindowDark()
{
    if (g_theme == WindowTheme::Dark)
        return true;
    if (g_theme == WindowTheme::Light)
        return false;
    return SDL_GetSystemTheme() == SDL_SYSTEM_THEME_DARK;
}

void ApplyWindowTheme()
{
    if (!TheApp().ui)
        return;
    const bool dark = WindowDark();
    const Palette& p = dark ? kDark : kLight;
    const Win& w = (*TheApp().ui)->global<Win>();
    w.set_face(C(p.face));
    w.set_window(C(p.window));
    w.set_text(C(p.text));
    w.set_disabled_text(C(p.disabledText));
    w.set_button(C(p.button));
    w.set_button_border(C(p.buttonBorder));
    w.set_hover(C(p.hover));
    w.set_hover_border(C(p.hoverBorder));
    w.set_pressed(C(p.pressed));
    w.set_pressed_border(C(p.pressedBorder));
    w.set_field_border(C(p.fieldBorder));
    w.set_highlight(C(p.highlight));
    w.set_etch_dark(C(p.etchDark));
    w.set_etch_light(C(p.etchLight));
    w.set_info_back(C(p.infoBack));
    w.set_info_text(C(p.infoText));
    w.set_glyph(C(p.glyph));
    w.set_line(C(p.line));
    w.set_item_hover(C(p.itemHover));
    w.set_item_selected(C(p.itemSelected));
    w.set_header(C(p.header));
    w.set_frame(C(p.frame));
    w.set_disabled_border(C(p.disabledBorder));
    w.set_menu_back(C(p.menuBack));
    w.set_menu_border(C(p.menuBorder));
    w.set_menu_hover(C(p.menuHover));
    w.set_menu_hover_border(C(p.menuHoverBorder));
    w.set_track(C(p.track));
    w.set_track_back(C(p.trackBack));
    w.set_thumb(C(p.thumb));
    w.set_thumb_hover(C(p.thumbHover));
    w.set_arrow(C(p.arrow));
    w.set_link(C(p.link));
    w.set_stripe_a(C(p.stripeA));
    w.set_stripe_b(C(p.stripeB));
    w.set_accent(C(p.accent));
    w.set_accent_pressed(C(p.accentPressed));
    w.set_shadow(slint::Color::from_argb_uint8(p.shadow, 0, 0, 0));
    w.set_dark(dark);
    (*TheApp().ui)->set_dark(dark);   // the style's palette: the menu bar
    commands::RefreshStates();
    TheApp().dirty = true;
}

void SetWindowTheme(WindowTheme theme)
{
    g_theme = theme;
    Save();
    ApplyWindowTheme();
}

// GUI > Window Theme (commands of the port, tools/gen_ui.py).
MED_UI_STARTUP(2)
{
    Load();
    const std::pair<int, WindowTheme> items[] = {
        {41001, WindowTheme::System}, {41002, WindowTheme::Light}, {41003, WindowTheme::Dark}};
    for (auto [id, theme] : items)
        commands::Register(id, {[t = theme] { SetWindowTheme(t); }, nullptr, [t = theme] { return g_theme == t; }});
    ApplyWindowTheme();
}

} // namespace ui
