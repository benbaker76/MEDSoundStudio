// The GL-drawn windows (GlWidget) in the holes of the Slint layout: the
// tracker, the sample editor's waveform, the custom controls of MED's
// dialogs ... Each is attached to a slot (editor/Slots.h); the slot's
// GlArea (app/ui/glarea.slint) reports where it is and passes its input.
#pragma once

#include "editor/GlWidget.h"
#include "editor/TrackerView.h"
#include "gfx/MsdfText.h"

#include <cstdint>
#include <map>
#include <set>
#include <string>

namespace editor {

class EditorHost {
public:
    EditorHost();

    // Puts a widget in a slot (replacing what was there); the widget stays
    // the caller's. `group` names who owns it (a panel's name, "dialog:142")
    // so HideGroup can blank them all when their panel closes.
    void Attach(int slot, GlWidget* w, const std::string& group = {});
    // Takes the widget out (only if it is still the one in the slot, when given).
    void Detach(int slot, GlWidget* w = nullptr);
    GlWidget* At(int slot) const;
    // A panel or dialog went away: its areas are no longer on screen.
    // Hidden stays hidden until ShowGroup: Slint may still report the old
    // area's geometry while it takes it down (the panel's layout collapsing),
    // after the hide.
    void HideGroup(const std::string& group);
    void ShowGroup(const std::string& group);

    // From the GlAreas (window coordinates, logical px).
    void SetArea(int slot, const gfx::Rect& logical);
    void Draw(gfx::MsdfText& text, float scale);
    // The ground colour of the views; the key colour is one step from it.
    uint32_t Ground() const { return tracker_.Theme().ground; }

    bool KeyPressed(int slot, const Key& k);
    bool KeyReleased(int slot, const Key& k);
    void Pointer(int slot, Mouse m);
    void Moved(int slot, float x, float y);
    bool Scroll(int slot, float dx, float dy, const Mouse& at);
    void Focused(int slot, bool focus);
    // The slot with the keyboard focus (0: none of the GL areas).
    int FocusSlot() const { return focus_; }
    // Gives a slot's GlArea the keyboard (SetFocus to a window).
    void RequestFocus(int slot);

    TrackerView& Tracker() { return tracker_; }

private:
    struct Entry {
        GlWidget* widget = nullptr;
        gfx::Rect area{};   // as last reported, kept while no widget is attached
        std::string group;
    };
    std::map<int, Entry> slots_;
    std::set<std::string> hidden_;
    int focus_ = 0;
    // double clicks (Slint reports only downs and ups)
    uint64_t lastDownMs_ = 0;
    int lastDownSlot_ = 0;
    float lastDownX_ = 0, lastDownY_ = 0;
    Mouse::Button lastDownButton_ = Mouse::Button::None;
    bool pressed_ = false;
    TrackerView tracker_;
};

} // namespace editor
