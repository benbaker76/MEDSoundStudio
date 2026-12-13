// VSTWidget (0x4C6DD0): the window a plug-in's editor lives in (MED: a Qt
// tool window staying on top, made by VSTPlugin::showEditor 0x4D6AD0, with
// VSTPluginProxy's 32-px preset bar over the host widget the plug-in drew
// into, and a 40 ms timer calling the plug-in's idle).
//
// Here the window is a frame over the main window (VstLayer's
// EditorWindow): caption, preset bar and, for a plug-in without its own
// editor, the generic editor (a GL view). A plug-in with its own editor
// draws into a NativeWindow beside the main window; the frame then holds
// the preset bar only.
#pragma once

#include "vst/GenericEditor.h"
#include "vst/NativeWindow.h"

#include "main.h"   // VstEditorRow (app/ui/panels/vst.slint)

#include <med/VstUi.h>

#include <slint.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace vst {

class VSTWidget {
public:
    // 0x4C6DD0: the container (hidden), its idle timer started (40 ms).
    // The native host window is made now: the plug-in's effEditOpen comes
    // before anything says whether it has an editor.
    VSTWidget(int id, int slot, med::VstEditorClient& client, SDL_Window* parent, const std::string& title);
    // 0x4C6EE0 (0x4C6ED0, 0x4C8600: Qt's deleting destructors): the timer
    // goes; if the user closed the window (not showEditor(false)) the
    // plug-in gets effEditClose through VstEditorClient::editorClosed.
    ~VSTWidget();
    VSTWidget(const VSTWidget&) = delete;
    VSTWidget& operator=(const VSTWidget&) = delete;

    int Id() const { return id_; }
    int Slot() const { return slot_; }
    void* NativeHost() const { return native_ ? native_->Handle() : nullptr; }

    // VstUi::resizeEditorWindow: the plug-in's size (and the container's).
    void Resize(int hostW, int hostH, int containerW, int containerH);
    // VstUi::showEditorWindow: x, y = -1000 lets the program place it.
    void Show(int x, int y);
    bool Visible() const { return visible_; }
    bool Position(int& x, int& y) const;
    // VstUi::refreshEditorControls: the preset list, the generic editor.
    void RefreshControls();

    // The frame's caption was dragged (window coordinates).
    void Moved(float x, float y);
    // The preset bar (VSTPluginProxy's slots, 0x4D4870 / 0x4CD570 / 0x4CCEA0).
    void PresetChosen(int index);
    // "Save As...": the names offered (HostUi asks for one) ...
    std::vector<std::string> PresetNamesForSaving() const;
    // ... and the one given.
    void SavePresetNamed(const std::string& name);
    void DeletePreset();

    // showEditor(false) / the plug-in's end destroys the window: no
    // editorClosed from the destructor (MED's +24).
    void MarkClosed();

    // Closed by the user (the frame's close box, the native window's):
    // the window is destroyed with editorClosed sent.
    void CloseByUser();
    // Called after the editor was closed by the user (HostUi forgets it).
    std::function<void(VSTWidget*)> onUserClosed;
    // The frame's row must be rebuilt (presets, size, mode).
    std::function<void(VSTWidget*)> onChanged;

    // The frame's state for VstLayer.
    VstEditorRow Row() const;

private:
    // 0x4C6DD0's timer slot tick25: FXPlugin::idle (0x4D57F0) and the
    // generic editor's updateControls.
    void Tick25();
    bool HasNativeEditor() const;

    int id_;
    int slot_;
    med::VstEditorClient* client_;          // +28 VSTPluginProxy* in MED (the plug-in, here)
    std::string title_;
    slint::Timer idleTimer_;                // +20 QTimer*
    bool editorClosed_ = false;             // +24
    std::unique_ptr<NativeWindow> native_;
    bool nativeUsed_ = false;               // the plug-in drew into native_
    std::unique_ptr<GenericEditor> generic_;
    bool visible_ = false;
    bool placed_ = false;
    float x_ = 0, y_ = 0;                   // the frame, in the main window
    int hostW_ = 0, hostH_ = 0;
    int containerW_ = 400;
    int preset_ = 0;                        // the combo box's index
};

} // namespace vst
