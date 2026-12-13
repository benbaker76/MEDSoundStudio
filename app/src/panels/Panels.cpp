#include "panels/Panels.h"

#include "App.h"
#include "Commands.h"
#include "ui/Startup.h"

#include <map>
#include <string>
#include <vector>

namespace panels {

namespace {

std::map<Id, std::vector<std::function<void(bool)>>> g_listeners;

const Panels& G() { return (*TheApp().ui)->global<Panels>(); }

void Set(Id p, bool on)
{
    switch (p) {
    case Id::InstrumentList: G().set_instrument_list(on); break;
    case Id::InstrumentPool: G().set_instrument_pool(on); break;
    case Id::SampleEditor: G().set_sample_editor(on); break;
    case Id::TrackProperties: G().set_track_properties(on); break;
    case Id::MidiMessages: G().set_midi_messages(on); break;
    }
}

constexpr Id kAll[] = {Id::InstrumentList, Id::InstrumentPool, Id::SampleEditor, Id::TrackProperties,
                       Id::MidiMessages};

} // namespace

const char* Name(Id p)
{
    switch (p) {
    case Id::InstrumentList: return "instrument-list";
    case Id::InstrumentPool: return "instrument-pool";
    case Id::SampleEditor: return "sample-editor";
    case Id::TrackProperties: return "track-properties";
    case Id::MidiMessages: return "midi-messages";
    }
    return "";
}

bool Shown(Id p)
{
    switch (p) {
    case Id::InstrumentList: return G().get_instrument_list();
    case Id::InstrumentPool: return G().get_instrument_pool();
    case Id::SampleEditor: return G().get_sample_editor();
    case Id::TrackProperties: return G().get_track_properties();
    case Id::MidiMessages: return G().get_midi_messages();
    }
    return false;
}

void Show(Id p, bool shown)
{
    if (Shown(p) == shown)
        return;
    if (shown)
        TheApp().editors.ShowGroup(Name(p));
    Set(p, shown);
    if (!shown)
        TheApp().editors.HideGroup(Name(p));
    for (auto& fn : g_listeners[p])
        fn(shown);
    commands::RefreshStates();
    TheApp().dirty = true;
}

void Toggle(Id p)
{
    Show(p, !Shown(p));
}

void OnShown(Id p, std::function<void(bool)> fn)
{
    g_listeners[p].push_back(std::move(fn));
}

// The close boxes, and each panel's command as a toggle until its port
// registers its own.
MED_UI_STARTUP(1)
{
    G().on_closed([](slint::SharedString name) {
        const std::string n(name.data(), name.size());
        for (Id p : kAll)
            if (n == Name(p))
                Show(p, false);
    });
    const std::pair<int, Id> cmds[] = {{40045, Id::InstrumentList}, {40058, Id::InstrumentPool},
                                       {40043, Id::SampleEditor}, {40112, Id::TrackProperties},
                                       {40046, Id::MidiMessages}};
    for (auto [cmd, p] : cmds)
        commands::Register(cmd, {[p = p] { Toggle(p); }, nullptr, [p = p] { return Shown(p); }});
}

} // namespace panels
