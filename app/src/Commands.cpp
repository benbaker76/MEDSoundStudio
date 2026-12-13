#include "Commands.h"

#include "App.h"
#include "LangStrings.h"
#include "generated/Commands.h"

#include <map>
#include <memory>
#include <vector>

namespace commands {

namespace {

std::map<int, Handler> g_handlers;
std::shared_ptr<slint::VectorModel<CommandState>> g_states;

const generated::MenuNode* FindNode(std::span<const generated::MenuNode> items, int id)
{
    for (const auto& n : items) {
        if (n.children) {
            if (const auto* f = FindNode({n.children, n.count}, id))
                return f;
        } else if (n.text && n.id == id) {
            return &n;
        }
    }
    return nullptr;
}

std::string CommandName(int id)
{
    for (auto m : {generated::MenuId::Main, generated::MenuId::SampleEditor, generated::MenuId::SynthEditor,
                   generated::MenuId::InstrumentPool})
        if (const auto* n = FindNode(generated::Menu(m), id))
            return n->text;
    return "command " + std::to_string(id);
}

} // namespace

void Register(int id, Handler h)
{
    g_handlers[id] = std::move(h);
}

Handler Get(int id)
{
    auto it = g_handlers.find(id);
    return it == g_handlers.end() ? Handler{} : it->second;
}

bool Registered(int id)
{
    auto it = g_handlers.find(id);
    return it != g_handlers.end() && it->second.run;
}

bool Enabled(int id)
{
    auto it = g_handlers.find(id);
    return it == g_handlers.end() || !it->second.enabled || it->second.enabled();
}

bool Checked(int id)
{
    auto it = g_handlers.find(id);
    return it != g_handlers.end() && it->second.checked && it->second.checked();
}

void Init()
{
    const auto ids = generated::CommandIds();
    g_states = std::make_shared<slint::VectorModel<CommandState>>(
        std::vector<CommandState>(ids.size(), CommandState{true, false, false}));
    const auto& g = (*TheApp().ui)->global<Commands>();
    g.set_states(g_states);
    g.on_run([](int id) { Run(id); });
    RefreshStates();
}

void Run(int id)
{
    auto it = g_handlers.find(id);
    if (it == g_handlers.end() || !it->second.run) {
        SetStatus("Not ported yet: " + CommandName(id));
        return;
    }
    it->second.run();
    RefreshStates();
    TheApp().dirty = true;
}

void RefreshControl(int id)
{
    const int i = generated::CommandIndex(id);
    if (i < 0 || !g_states)
        return;
    CommandState s{true, false, false};
    auto it = g_handlers.find(id);
    if (it != g_handlers.end()) {
        if (it->second.enabled)
            s.enabled = it->second.enabled();
        if (it->second.checked) {
            s.checkable = true;
            s.checked = it->second.checked();
        }
    }
    const CommandState old = g_states->row_data(size_t(i)).value_or(CommandState{});
    if (old.enabled != s.enabled || old.checkable != s.checkable || old.checked != s.checked)
        g_states->set_row_data(size_t(i), s);
}

void RefreshStates()
{
    for (int id : generated::CommandIds())
        RefreshControl(id);
}

} // namespace commands
