// MED's own window classes inside its dialogs (RegisterClass'd controls:
// NoteButtonClass, NoteAndFreqClass, SynthWaveClass, OctaColorSelectClass,
// HexEditClass ...), drawn with GL into the dialog's GlArea for the control
// (tools/gen_dialogs.py gives each one a slot).
//
// A port derives from CustomControl (a GlWidget: Paint, KeyDown,
// MouseEvent ...), keeps the messages MED sent the control as methods (or
// through Message, for code that sent raw ids), and registers its class at
// start-up:
//
//     MED_UI_STARTUP(10) { ui::RegisterCustomClass("NoteButtonClass", [] { return std::make_unique<NoteButton>(); }); }
//
// The dialog creates one per control of that class before OnInit (Win32
// created the child windows before WM_INITDIALOG); the dialog's port
// reaches it with Dialog::Custom<NoteButton>(IDC_...). A class nobody has
// registered yet is drawn as a labelled placeholder.
#pragma once

#include "editor/GlWidget.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace ui {

class Dialog;
class CustomControl;
std::unique_ptr<CustomControl> CreateCustomControl(const std::string& className);

class CustomControl : public editor::GlWidget {
public:
    // The dialog it is in, and its control id (GetDlgCtrlID).
    Dialog* Owner() const { return owner_; }
    int Id() const { return id_; }
    const std::string& ClassName() const { return class_; }
    bool Enabled() const { return enabled_; }

    // SendMessage(control, msg, wParam, lParam) for messages ported as ids.
    virtual intptr_t Message(uint32_t msg, uintptr_t wParam, intptr_t lParam)
    {
        (void)msg; (void)wParam; (void)lParam;
        return 0;
    }
    // EnableWindow.
    virtual void SetEnabled(bool on) { enabled_ = on; Invalidate(); }
    // Called once the dialog exists, before its OnInit (WM_CREATE).
    virtual void Created() {}

protected:
    // WM_COMMAND to the parent: the dialog's OnCommand(Id(), code).
    void NotifyParent(int code);

private:
    friend class Dialog;
    friend std::unique_ptr<CustomControl> CreateCustomControl(const std::string& className);
    Dialog* owner_ = nullptr;
    int id_ = 0;
    std::string class_;
    bool enabled_ = true;
};

using CustomFactory = std::function<std::unique_ptr<CustomControl>()>;
void RegisterCustomClass(const std::string& className, CustomFactory factory);
// A control of the class (a placeholder for one not registered).
std::unique_ptr<CustomControl> CreateCustomControl(const std::string& className);

} // namespace ui
