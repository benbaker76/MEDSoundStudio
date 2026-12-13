// MED's commands: the menu items and toolbar buttons by their WM_COMMAND id
// (OctaMEDWin's WM_COMMAND switch 0x44B760 is ported as handlers that each
// part registers: mainwin/OctaMEDWinCommands.cpp the main window's), and the state of each (enabled, checked)
// that the menus and toolbar show (MED's CmdStateMgr at g_app+552, its
// CheckMenuItem / EnableMenuItem calls).
#pragma once

#include <functional>

namespace commands {

// Binds the Commands global's run callback and fills its state model.
void Init();
// Runs a command (menu item, toolbar button, posted WM_COMMAND).
void Run(int id);
// Recomputes every command's state (after a song, player or panel change).
void RefreshStates();
// MED's DialogManager::refreshControl / CmdStateMgr::update for one id.
void RefreshControl(int id);

// A handler for a command id. Handlers are registered by the parts of the
// program that port them (panels, dialogs); unregistered ids report
// "not ported yet" in the status bar.
struct Handler {
    Handler() = default;
    Handler(std::function<void()> r, std::function<bool()> e = {}, std::function<bool()> c = {})
        : run(std::move(r)), enabled(std::move(e)), checked(std::move(c)) {}
    std::function<void()> run;
    std::function<bool()> enabled;   // null: always
    std::function<bool()> checked;   // null: not checkable
};
void Register(int id, Handler h);
bool Registered(int id);
// The handler registered for an id (empty when none), to wrap it.
Handler Get(int id);
// A command's state as its handler gives it (for menus built in C++).
bool Enabled(int id);
bool Checked(int id);

} // namespace commands
