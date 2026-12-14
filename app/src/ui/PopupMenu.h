// TrackPopupMenu: one of MED's MENU resources (or a menu built at run time,
// as MED's AppendMenu calls did) as a popup in the window (win.slint's
// ContextMenu). The chosen command id goes to `picked`, or to
// commands::Run when none is given (MED's WM_COMMAND to the window).
// Entries take their enabled / checked state from the command handlers
// (commands::Enabled / Checked) unless given.
//
// Limits of the popup: one level of submenu (the first submenu entry's);
// a menu in columns (columnBreak) has none.
#pragma once

#include "generated/Commands.h"

#include <functional>
#include <span>
#include <string>
#include <vector>

namespace ui {

struct MenuItem {
    int id = 0;
    std::string text;           // MED's text ('&' mnemonics are dropped; "\t" starts the shortcut)
    bool enabled = true;
    bool checked = false;
    bool separator = false;
    std::vector<MenuItem> sub;  // a submenu
    bool columnBreak = false;   // MF_MENUBREAK: starts a new column (the menu is shown in columns)
};

// x, y: window coordinates, logical px (a GlWidget's Area() plus the mouse).
void PopupMenu(const std::vector<MenuItem>& items, float x, float y, std::function<void(int id)> picked = {});
// The `index`-th popup of a MENU resource (MED's GetSubMenu(menu, index)).
void PopupMenu(generated::MenuId menu, int index, float x, float y, std::function<void(int id)> picked = {});
// A MENU resource's entries as MenuItems (to change before showing).
std::vector<MenuItem> MenuItems(std::span<const generated::MenuNode> nodes);

} // namespace ui
