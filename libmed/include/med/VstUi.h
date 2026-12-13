// VstUi: the UI the VST layer asks the program for, in place of the Qt
// widgets MED created from inside the VST code (VstConfig dialog, scan
// splash, VSTWidget editor window with its preset bar, QFileDialog). ui.vst
// implements it and installs it with setVstUi(); the default does nothing
// (medcli, tests: plugins still load, scan and render).
//
// Also declares VstEditorClient, the editor-side calls the UI window makes
// back into the plugin (implemented by VSTPlugin).
//
// New code (no MED address) except where noted.
#pragma once

#include <string>
#include <vector>

namespace med {

class VstConfigInterface;
class VSTPluginProxy;

// A plugin's editor, as seen by the window that hosts it (VSTWidget in MED:
// a 32-px preset bar above a host area; the container is at least 400 px wide).
class VstEditorClient {
public:
    virtual ~VstEditorClient() = default;
    // effGetProductString(48) (window title; empty when the plugin gives none).
    virtual std::string editorTitle() = 0;
    // effEditOpen(nativeParent) + effEditGetRect (min 100x100). Returns the
    // plugin's child window (MED: GetWindow(host, GW_CHILD), kept at
    // VSTPlugin+32) or nullptr when the plugin has no editor: the UI then
    // shows the generic parameter panel from presets().
    virtual void* editorAttach(void* nativeParent, int& width, int& height) = 0;
    // 25 Hz timer (VSTWidget::tick25 -> FXPlugin::idle 0x4D57F0).
    virtual void editorIdle() = 0;
    // Window closed by the user (VSTWidget's destructor 0x4C6EE0):
    // effEditClose(15); the window and preset model are forgotten. x/y are
    // not kept: MED saved the position only in showEditor(false) / getState.
    // Not called for windows destroyed through destroyEditorWindow.
    virtual void editorClosed(int x, int y) = 0;
    // Preset list / generic parameters for the preset bar.
    virtual VSTPluginProxy& presets() = 0;
};

struct VstEditorWindow {
    void* window = nullptr;      // the container (VSTPlugin+48 QPointer<VSTWidget>)
    void* nativeHost = nullptr;  // the area the plugin draws into (+52 QPointer<QWidget>), passed to effEditOpen
};

class VstUi {
public:
    virtual ~VstUi() = default;

    // QApplication::activeWindow() (sub_5F3130) in FXEngine::createPlugin /
    // restorePlugin / showConfig: the parent for plugin and config windows.
    virtual void* mainWindow() { return nullptr; }

    // --- VstConfig dialog (VSTPluginProvider::showConfig 0x4D46D0) ---
    // Modal. The dialog calls iface while open; returns the "Steinberg mode"
    // checkbox (cbSteinberg) state at close.
    virtual bool execConfigDialog(VstConfigInterface& /*iface*/, void* /*parent*/, bool steinbergMode) {
        return steinbergMode;
    }
    // VSTPluginProvider::refreshConfigDialog 0x4D3DD0: folder list (native separators).
    virtual void setConfigFolders(const std::vector<std::string>& /*folders*/) {}
    // Disabled while a rescan runs.
    virtual void setConfigDialogEnabled(bool /*enabled*/) {}
    // QFileDialog::getExistingDirectory (addFolder 0x4D4030). Empty = cancelled.
    virtual std::string chooseFolder(const std::string& /*title*/, const std::string& /*startDir*/) { return {}; }

    // --- VstScanSplash (0x4C6480): 480x100, "MED Sound Studio VST", message "Testing VST: <name>" ---
    virtual void showScanSplash(const std::string& /*message*/) {}
    virtual void hideScanSplash() {}

    // --- Editor window (VSTPlugin::showEditor 0x4D6AD0) ---
    // Create the container (tool window, stays on top) at x/y (-1000,-1000 =
    // let the system place it) with the given title; not yet shown.
    virtual VstEditorWindow createEditorWindow(VstEditorClient& /*client*/, void* /*parent*/,
                                               const std::string& /*title*/) { return {}; }
    // Size of the host area and of the container (w >= 400, h + 32).
    virtual void resizeEditorWindow(const VstEditorWindow& /*w*/, int /*hostW*/, int /*hostH*/,
                                    int /*containerW*/, int /*containerH*/) {}
    virtual void showEditorWindow(const VstEditorWindow& /*w*/, int /*x*/, int /*y*/) {}
    // Returns the last position, then destroys the window.
    virtual void destroyEditorWindow(const VstEditorWindow& /*w*/, int& /*x*/, int& /*y*/) {}
    virtual bool isEditorWindowVisible(const VstEditorWindow& /*w*/) { return false; }
    // GetWindowRect of the plugin's child window (idle() follows its size).
    virtual bool nativeWindowSize(void* /*handle*/, int& /*w*/, int& /*h*/) { return false; }
    // GetWindow(host, GW_CHILD): the window the plugin created inside the
    // host area after effEditOpen; nullptr = the plugin has no editor.
    virtual void* nativeChildWindow(void* /*nativeHost*/) { return nullptr; }
    // QWidget::pos of the container (VSTPlugin::getState remembers it while
    // the editor is open). false = unknown.
    virtual bool editorWindowPos(const VstEditorWindow& /*w*/, int& /*x*/, int& /*y*/) { return false; }
    // The generic editor / preset bar must reload (after a preset or program change).
    virtual void refreshEditorControls(const VstEditorWindow& /*w*/) {}
};

VstUi& vstUi();
void setVstUi(VstUi* ui);   // nullptr restores the do-nothing default

// 0x4C6480 (VstScanSplash::show): vstUi().showScanSplash("Testing VST: " + pluginName).
void vstShowScanSplash(const std::string& pluginName);

}  // namespace med
