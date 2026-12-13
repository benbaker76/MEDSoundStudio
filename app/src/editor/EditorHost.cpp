#include "editor/EditorHost.h"

#include "editor/Slots.h"

#include "App.h"
#include "viz/VizSettings.h"

#include <SDL3/SDL.h>

#include <cmath>

namespace editor {

namespace {

// VT3's text effects from the visualization settings.
gfx::MsdfText::TextFx TrackerTextFx()
{
    const viz::Settings& v = viz::Current();
    gfx::MsdfText::TextFx fx;
    fx.effect = v.textEffect;
    fx.glowStrength = float(v.textGlow) / 100.0f;
    fx.glowWidth = float(v.textGlowWidth) / 100.0f;
    fx.glowHard = v.textGlowStroke ? 1.0f : 0.0f;
    fx.rainbowRate = float(v.rainbowSpeed) / 100.0f;
    return fx;
}

} // namespace

EditorHost::EditorHost()
{
    Attach(slot::Tracker, &tracker_, "tracker");
}

void EditorHost::Attach(int slot, GlWidget* w, const std::string& group)
{
    Entry& e = slots_[slot];
    if (e.widget && e.widget != w)
        e.widget->slot_ = 0;
    e.widget = w;
    e.group = group;
    if (w) {
        w->slot_ = slot;
        if (e.area.w != w->area_.w || e.area.h != w->area_.h) {
            w->area_ = e.area;
            if (w->Shown())
                w->Resized(e.area.w, e.area.h);
        }
        w->area_ = e.area;
    }
}

void EditorHost::Detach(int slot, GlWidget* w)
{
    auto it = slots_.find(slot);
    if (it == slots_.end() || (w && it->second.widget != w))
        return;
    if (it->second.widget)
        it->second.widget->slot_ = 0;
    it->second.widget = nullptr;
    if (focus_ == slot)
        focus_ = 0;
}

GlWidget* EditorHost::At(int slot) const
{
    auto it = slots_.find(slot);
    return it == slots_.end() ? nullptr : it->second.widget;
}

void EditorHost::HideGroup(const std::string& group)
{
    hidden_.insert(group);
    for (auto& [slot, e] : slots_)
        if (e.group == group)
            SetArea(slot, {});
}

void EditorHost::ShowGroup(const std::string& group)
{
    hidden_.erase(group);
}

void EditorHost::SetArea(int slot, const gfx::Rect& logical)
{
    Entry& e = slots_[slot];
    const bool resized = e.area.w != logical.w || e.area.h != logical.h;
    e.area = logical;
    if (e.widget) {
        e.widget->area_ = logical;
        if (resized && e.widget->Shown())
            e.widget->Resized(logical.w, logical.h);
    }
}

void EditorHost::Draw(gfx::MsdfText& text, float scale)
{
    // In slot order: the main views, the panels, then the dialogs' controls
    // (over what may lie under their dialog).
    for (auto& [slot, e] : slots_) {
        // Nothing attached: the hole shows the cleared ground. A closed
        // panel's or dialog's areas are not drawn, whatever Slint reported last.
        if (e.area.w <= 0 || e.area.h <= 0 || !e.widget || (!e.group.empty() && hidden_.count(e.group)))
            continue;
        Canvas c(text, e.area, scale);
        // the tracker's text effects (Settings > Visualizations, as VT3's
        // pattern editor): one setting for its batch, none for the others
        const bool fx = slot == slot::Tracker;
        if (fx)
            text.SetEffects(TrackerTextFx());
        e.widget->Paint(c);
        c.Flush();
        if (fx)
            text.SetEffects(gfx::MsdfText::TextFx{});
    }
    glDisable(GL_SCISSOR_TEST);
}

bool EditorHost::KeyPressed(int slot, const Key& k)
{
    GlWidget* w = At(slot);
    return w && w->KeyDown(k);
}

bool EditorHost::KeyReleased(int slot, const Key& k)
{
    GlWidget* w = At(slot);
    return w && w->KeyUp(k);
}

void EditorHost::Pointer(int slot, Mouse m)
{
    GlWidget* w = At(slot);
    if (m.kind == Mouse::Kind::Down) {
        const uint64_t now = SDL_GetTicks();
        if (slot == lastDownSlot_ && m.button == lastDownButton_ && now - lastDownMs_ <= 500 &&
            std::fabs(m.x - lastDownX_) <= 4 && std::fabs(m.y - lastDownY_) <= 4) {
            m.kind = Mouse::Kind::DoubleClick;   // WM_LBUTTONDBLCLK (instead of the second down)
            lastDownMs_ = 0;
        } else {
            lastDownMs_ = now;
        }
        lastDownSlot_ = slot;
        lastDownX_ = m.x;
        lastDownY_ = m.y;
        lastDownButton_ = m.button;
        pressed_ = true;
    } else if (m.kind == Mouse::Kind::Up) {
        pressed_ = false;
    }
    if (w)
        w->MouseEvent(m);
}

void EditorHost::Moved(int slot, float x, float y)
{
    GlWidget* w = At(slot);
    if (!w)
        return;
    Mouse m;
    m.kind = Mouse::Kind::Move;
    m.button = pressed_ ? lastDownButton_ : Mouse::Button::None;
    m.x = x;
    m.y = y;
    const SDL_Keymod mod = SDL_GetModState();
    m.shift = mod & SDL_KMOD_SHIFT;
    m.control = mod & SDL_KMOD_CTRL;
    m.alt = mod & SDL_KMOD_ALT;
    w->MouseEvent(m);
}

bool EditorHost::Scroll(int slot, float dx, float dy, const Mouse& at)
{
    GlWidget* w = At(slot);
    return w && w->Wheel(dx, dy, at);
}

void EditorHost::RequestFocus(int slot)
{
    if (!TheApp().ui)
        return;
    const auto& g = (*TheApp().ui)->global<GlInput>();
    g.set_focus_request_slot(slot);
    g.set_focus_request_serial(g.get_focus_request_serial() + 1);
}

void EditorHost::Focused(int slot, bool focus)
{
    if (focus)
        focus_ = slot;
    else if (focus_ == slot)
        focus_ = 0;
    if (GlWidget* w = At(slot)) {
        w->focus_ = focus;
        w->Focus(focus);
    }
}

} // namespace editor
