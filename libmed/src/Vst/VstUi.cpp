// The VstUi the VST layer talks to (a do-nothing one until the program
// installs its own) and the scan splash entry.
#include "med/VstUi.h"

namespace med {

namespace {
VstUi g_defaultVstUi;
VstUi* g_vstUi = &g_defaultVstUi;
}  // namespace

VstUi& vstUi() { return *g_vstUi; }

void setVstUi(VstUi* ui) { g_vstUi = ui ? ui : &g_defaultVstUi; }

// 0x4C6480 (VstScanSplash::show): MED created the QSplashScreen once
// (480x100, white, "MED Sound Studio VST" in Arial 22, colour 64,192,255),
// then showMessage(tr("Testing VST: ") + text, bottom-left, colour 0,32,64),
// show, processEvents. The drawing is the UI's.
void vstShowScanSplash(const std::string& pluginName) {
    vstUi().showScanSplash("Testing VST: " + pluginName);
}

}  // namespace med
