// The window theme (GUI > Window Theme, a port addition as in Vortex Tracker
// 3's Options): System (the desktop's light or dark, followed as it
// changes; the default), Light or Dark. It recolours the Win global (the
// Win32-look widgets, menus, the GL views' chrome through GetSysColor) and
// the style's palette (the menu bar). The tracker's own colours are MED's
// display settings and stay as they are.
//
// The choice is kept in the program's preferences file (SDL's pref path;
// the browser's persistent folder on the web), not in MED.cfg, which MED
// writes only on Settings > Save settings.
#pragma once

namespace ui {

enum class WindowTheme { System = 0, Light = 1, Dark = 2 };

WindowTheme CurrentWindowTheme();
void SetWindowTheme(WindowTheme theme);   // applies and saves
// Applies the saved theme (at start-up) and again when the desktop's
// changes while System is chosen (SDL_EVENT_SYSTEM_THEME_CHANGED).
void ApplyWindowTheme();
bool WindowDark();

} // namespace ui
