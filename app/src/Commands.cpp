#include "Commands.h"

#include "App.h"
#include "FileDialogs.h"
#include "LangStrings.h"
#include "generated/Commands.h"

#include <med/AppState.h>
#include <med/Errors.h>
#include <med/Host.h>
#include <med/MmdSaver.h>
#include <med/Player.h>
#include <med/Song.h>
#include <med/SongLoader.h>

#include <cstdio>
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

med::Song* Song() { return med::app().curSong.get(); }
med::Player* Player() { return med::app().player.get(); }

// Plays or stops through MED's Player, reporting MED's errors (another
// MED holding the player lock: string 289).
void Play(bool fromCursor, bool blockMode)
{
    if (!Song() || !Player())
        return;
    try {
        Player()->play(Song(), fromCursor, blockMode, true, false);
    } catch (const med::OM_Error& e) {
        if (e.showsMessage())
            med::host().messageBox(e.message(), med::loadStr(e.captionId()), med::MsgBoxButtons::Ok);
    }
    RefreshStates();
}

void Stop()
{
    if (Player())
        Player()->stop();
    RefreshStates();
}

bool PlayingSong() { return Player() && Player()->playing && !Player()->playPos.blockOnly; }
bool PlayingBlock() { return Player() && Player()->playing && Player()->playPos.blockOnly; }

// ---- File (app_newSong 0x447D80, app_openSongDialog 0x447ED0, cmd_saveSong
// 0x449D10 / app_saveSong 0x447B10, app_saveAsDialog 0x449CB0) -------------

// MED asked to save changes first (sub_4B37A0); the dialog layer brings it.
void NewSong()
{
    Stop();
    {
        std::lock_guard<std::recursive_mutex> g(med::app().songLock);
        med::app().curSong = std::make_unique<med::Song>(false);
    }
    TheApp().songPath.clear();
    med::app().modified = false;
    SongChanged();
}

void OpenSong(const std::string& path)
{
    std::unique_ptr<med::Song> song;
    try {
        song = med::SongLoader::loadSongFile(path);
    } catch (const med::OM_Error& e) {
        if (e.showsMessage())
            med::host().messageBox(e.message(), med::loadStr(e.captionId()), med::MsgBoxButtons::Ok);
        return;
    }
    if (!song) {
        SetStatus("Not a song MED can load: " + path);
        return;
    }
    Stop();
    {
        std::lock_guard<std::recursive_mutex> g(med::app().songLock);
        med::app().curSong = std::move(song);
    }
    TheApp().songPath = path;
    med::app().modified = false;
    SongChanged();
}

void SaveSongTo(const std::string& path)
{
    if (!Song())
        return;
    try {
        med::MmdSaver::saveMMD3(*Song(), path, true, true, false, 0, 0);
        TheApp().songPath = path;
        med::app().modified = false;
        SongChanged();
        SetStatus("Saved " + path);
    } catch (const med::OM_Error& e) {
        if (e.showsMessage())
            med::host().messageBox(e.message(), med::loadStr(e.captionId()), med::MsgBoxButtons::Ok);
    }
}

const std::vector<files::Filter> kSongFilters = {
    {"MED modules", "med;mmd0;mmd1;mmd2;mmd3"},
    {"Modules (MED, MOD, S3M, XM, IT)", "med;mod;s3m;xm;it"},
    {"MIDI files", "mid;midi"},
    {"All files", "*"},
};

void RegisterBuiltins()
{
    Register(40033, {NewSong});                                                 // File > New
    Register(40031, {[] { files::Open(kSongFilters, OpenSong); }});             // File > Open
    Register(40032, {[] {                                                       // File > Save
        if (TheApp().songPath.empty())
            files::Save({{"MED modules", "med"}}, "Untitled.med", SaveSongTo);
        else
            SaveSongTo(TheApp().songPath);
    }});
    Register(40004, {[] { files::Save({{"MED modules", "med"}}, "Untitled.med", SaveSongTo); }});  // Save As
    Register(40005, {[] { TheApp().running = false; }});                        // Exit (cmd_quit 0x448010)

    // Transport (cmd_playSong 0x4497E0 .. cmd_stop 0x4498A0).
    Register(40089, {[] { Play(false, false); }});                              // Play Song
    Register(40028, {[] {                                                       // Continue Song
        if (!Player() || !Player()->playing || Player()->playPos.blockOnly)
            Play(true, false);
        else
            Stop();
    }, nullptr, PlayingSong});
    Register(40030, {[] { Play(false, true); }});                               // Play Block
    Register(40091, {[] {                                                       // Continue Block
        if (PlayingBlock())
            Stop();
        else
            Play(true, true);
    }, nullptr, PlayingBlock});
    Register(40029, {Stop});                                                    // Stop
}

} // namespace

void Register(int id, Handler h)
{
    g_handlers[id] = std::move(h);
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
    RegisterBuiltins();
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
