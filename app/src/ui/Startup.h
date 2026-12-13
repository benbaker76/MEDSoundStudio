// Start-up hooks: each part of the program (a panel, a dialog's port, the
// MIDI backend) registers what it must do once the window exists (bind its
// global's callbacks, register its commands and custom window classes)
// without main.cpp knowing it:
//
//     MED_UI_STARTUP(50) { commands::Register(40185, {...}); }
//
// Lower orders run first: 0..9 the framework, 10..49 custom window classes,
// 50.. the rest.
#pragma once

namespace ui {

struct Startup {
    Startup(int order, void (*fn)());
};
void RunStartups();

} // namespace ui

#define MED_UI_STARTUP_CAT2(a, b) a##b
#define MED_UI_STARTUP_CAT(a, b) MED_UI_STARTUP_CAT2(a, b)
#define MED_UI_STARTUP(order)                                                                       \
    static void MED_UI_STARTUP_CAT(medStartup_, __LINE__)();                                        \
    static ::ui::Startup MED_UI_STARTUP_CAT(medStartupReg_, __LINE__)(order,                       \
                                                                       &MED_UI_STARTUP_CAT(medStartup_, __LINE__)); \
    static void MED_UI_STARTUP_CAT(medStartup_, __LINE__)()
