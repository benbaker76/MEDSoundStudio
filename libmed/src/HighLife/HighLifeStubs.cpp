// The CHighLife members the built engine files reach that live in the parts
// of HighLife libmed does not build: the Win32 editor (HighLifeGui.cpp,
// HighLifeGuiPaint.cpp: the window procedure's handlers and the repaint
// request) and the VST-hosting feature (HighLifeVstHost.cpp: its mix-in).
// libmed has no HighLife editor yet (the UI is a later stage) and never
// hosts a plugin inside HighLife (host_plug stays null), so these do nothing.
// wav_save (HighLifeWav.cpp, reached only from the sfz export's file dialog)
// is not built either: its RIFF structs use `long`, 8 bytes on LP64.
//
// crs_lock / crs_unlock are empty as in MED.exe's build (0x40E0F0 / 0x40E100);
// MED serialised HighLife calls under its song lock, and libmed's callers do
// the same (med/HighLife.h).
#include "HighLifeDefines.h"
#include "Highlife.h"

// 0x40E0F0
void CHighLife::crs_lock(void) {}
// 0x40E100
void CHighLife::crs_unlock(void) {}

void CHighLife::gui_refresh(void) {}
void CHighLife::gui_command(HWND const, int const) {}
void CHighLife::gui_timer(HWND const) {}
void CHighLife::gui_mouse_down(HWND const, int, int) {}
void CHighLife::gui_mouse_move(HWND const, int, int) {}
void CHighLife::gui_mouse_up(HWND const, int, int) {}
void CHighLife::gui_paint(HDC const) {}

void CHighLife::host_process_mix(float*, float*, int const) {}

void CHighLife::wav_save(HWND const, hlf_Zone*, char*) {}
