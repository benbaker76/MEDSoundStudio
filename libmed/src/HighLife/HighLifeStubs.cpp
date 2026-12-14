// The CHighLife members the built engine files reach that live in the parts
// of HighLife libmed does not build: the VST-hosting feature
// (HighLifeVstHost.cpp: its mix-in). libmed never hosts a plugin inside
// HighLife (host_plug stays null), so it does nothing. (The editor,
// HighLifeGui.cpp / HighLifeGuiPaint.cpp, and the .wav export are built:
// HighLifeWin32.cpp.)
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

void CHighLife::host_process_mix(float*, float*, int const) {}

// The editor's VSTi-hosting buttons (HighLifeVstHost.cpp: load a VST
// instrument inside HighLife, open its editor, sample it into zones, free
// it). Not built yet: the load button says so.
void CHighLife::host_open_vst_dialog(HWND const hwnd)
{
    MessageBox(hwnd, "Hosting a VST instrument inside HighLife is not available in this version yet.",
               "discoDSP HighLife", MB_OK | MB_ICONINFORMATION);
}
void CHighLife::host_open_plugin_editor(HWND const) {}
void CHighLife::host_generate_preset(HWND) {}
void CHighLife::host_instance_free(void) {}
