// CHighLife's critical section. (The editor runs on HighLifeWin32.cpp; the
// VST hosting is libmed's own, HighLifeVstHost.cpp.)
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
