#include "mainwin/OctaMEDApp.h"

#include "App.h"
#include "Commands.h"
#include "FileDialogs.h"
#include "LangStrings.h"
#include "dialogs/MessageBox.h"
#include "mainwin/OctaMEDWin.h"
#include "mainwin/SongFileState.h"
#include "mainwin/StatusMsg.h"
#include "platform/Web.h"
#include "ui/HostEvents.h"

#include <med/AppRegistry.h>
#include <med/AppState.h>
#include <med/BlockEdit.h>
#include <med/Config.h>
#include <med/ConfigSetting.h>
#include <med/EditOps.h>
#include <med/Errors.h>
#include <med/Host.h>
#include <med/InstrPool.h>
#include <med/MEDRegistryKey.h>
#include <med/MidiIn.h>
#include <med/MidiOut.h>
#include <med/MidiSync.h>
#include <med/MmdSaver.h>
#include <med/PatchNames.h>
#include <med/Paths.h>
#include <med/Player.h>
#include <med/ProgKeys.h>
#include <med/SmfWriter.h>
#include <med/Song.h>
#include <med/SongLoader.h>
#include <med/StandaloneExe.h>

#include <SDL3/SDL.h>

#include <cstdio>
#include <cctype>
#include <filesystem>
#include <vector>

namespace mainwin {

namespace {

med::AppState& A() { return med::app(); }
med::Song* Song() { return A().curSong.get(); }

void Report(const med::OM_Error& e)
{
    if (e.showsMessage())
        ui::MessageBox(e.message(), med::loadStr(e.captionId()), ui::MB_OK | ui::MB_ICONEXCLAMATION);
}

// msgBoxStr (0x4B07B0): a language string in a message box.
void MsgBoxStr(int id, unsigned style, std::function<void(int)> done = {})
{
    ui::MessageBox(med::loadStr(id), med::loadStr(284), style, std::move(done));
}

// FileReq's filter tables (FileReq::getFilterTable 0x460D00, off_D5317C ..):
// {language string, pattern}.
struct FilterDesc {
    int strId;
    const char* pattern;
};
constexpr FilterDesc kModuleLoad[] = {   // type 0
    {655, "med;mod;s3m;xm;it;mid"}, {656, "med"}, {660, "mod"}, {661, "s3m"},
    {662, "xm"}, {663, "it"}, {664, "mid"}, {666, "*"}};
constexpr FilterDesc kModuleSaveMulti[] = {   // type 1: several songs in the module
    {656, "med"}, {657, "med"}, {658, "med"}, {659, "med"}, {665, "mid"}, {697, "exe"}};
constexpr FilterDesc kModuleSaveSingle[] = {   // type 2: one song
    {656, "med"}, {657, "med"}, {664, "mid"}, {697, "exe"}};
constexpr FilterDesc kInstrumentLoad[] = {   // type 3
    {666, "*"}, {667, "wav"}, {668, "aif;snd"}, {669, "svx;iff"}, {670, "maud"}};

template <size_t N>
std::vector<files::Filter> Filters(const FilterDesc (&t)[N])
{
    std::vector<files::Filter> v;
    for (const FilterDesc& d : t)
        v.push_back({med::loadStr(d.strId), d.pattern});
    return v;
}

// FileReq::requestLoad (0x461A30) on a FileReq: the chosen file's directory
// and name and the filter index are remembered in it.
template <size_t N>
void RequestLoad(SongFileState& req, const FilterDesc (&t)[N], std::function<void()> chosen)
{
    files::Open(Filters(t), req.dir, req.filterIndex, [&req, chosen](const std::string& path, int filter) {
        req.setPath(path);
        req.filterIndex = filter;
        chosen();
    });
}

// The registry store's file (MED's HKCU key), in the user's settings folder.
std::filesystem::path RegistryFile()
{
    char* pref = SDL_GetPrefPath("RBF Software", "MED SoundStudio");
    std::filesystem::path p = pref ? std::filesystem::path(pref) / "registry.cfg" : std::filesystem::path("registry.cfg");
    SDL_free(pref);
    return p;
}

// The windows' song-related state after a new song: the main window's
// title, instrument combo box, command states.
void AfterSongReplaced()
{
    SongChanged();
}

} // namespace

// ============================================================================
// OctaMEDApp
// ============================================================================

namespace OctaMEDApp {

// 0x4B9DE0 (the engine half; the window is OctaMEDWin::Create).
void Construct()
{
    med::AppState& a = A();
    a.curDir = std::filesystem::current_path().string();
    a.versionShort = MED_VERSION;
    a.versionStr = std::string(MED_VERSION) + " (Sep 14 2010)";
    // "HKEY_CURRENT_USER/Software/%s/%s %s": the registry key and its
    // Settings subkey for the ConfigSettings.
    med::RegistryStore::instance().load(RegistryFile());
    auto key = std::make_unique<med::MEDRegistryKey>("HKEY_CURRENT_USER/Software/" + a.companyName + "/" + a.appName +
                                                     " " + a.versionShort);
    if (!key->isOpen())
        key->create();
    {
        med::MEDRegistryKey settings(*key, "Settings");
        med::ConfigRegistry::instance().attach(settings);
    }
    med::setAppRegistryKey(std::move(key));
    // LanguageDLL: oct_de.dll / oct_fr.dll's string tables.
    const std::string dll = med::languageDll();
    if (dll == "oct_de.dll")
        strings::SetLanguage(strings::Language::German);
    else if (dll == "oct_fr.dll")
        strings::SetLanguage(strings::Language::French);
    a.editOps = std::make_unique<med::EditOps>();
    if (!a.patchNames)
        a.patchNames = std::make_unique<med::PatchNames>();
    if (!a.instrPool)
        a.instrPool = std::make_unique<med::InstrPool>();
    if (!a.progKeys) {
        // TODO(integration): MED's constructor (0x470430) caught what
        // ProgKeys::load threw (a missing ProgKeys.cfg); libmed's does not yet.
        try {
            a.progKeys = std::make_unique<med::ProgKeys>();
        } catch (const med::OM_Error& e) {
            med::debugTrace("ProgKeys: %s\n", e.message().c_str());
        }
    }
}

void ConstructMidi()
{
    med::AppState& a = A();
    // TODO(integration): MidiOut / MidiIn enumerate med::midiDevices(); ui-vst-midi
    // installs it in its start-up hook, so they are made after RunStartups unless
    // that port made them already.
    try {
        if (!a.midiOut)
            a.midiOut = std::make_unique<med::MidiOut>();
        if (!a.midiIn)
            a.midiIn = std::make_unique<med::MidiIn>();
    } catch (const med::OM_Error& e) {
        Report(e);
    }
    // OctaMEDWin::create: MidiIn::pushSink(the main window's MidiSink).
    static med::MainWindowMidiSink sink;
    if (a.midiIn)
        a.midiIn->pushSink(&sink);
    // PatchNames::loadDefaults (end of the constructor).
    if (a.patchNames)
        a.patchNames->loadDefaults();
}

// 0x4B8920
void Destroy()
{
    med::AppState& a = A();
    if (a.midiIn) {
        a.midiIn->popSink();
        a.midiIn->close();
    }
    a.editOps.reset();
    med::RegistryStore::instance().save();
}

// 0x4B37A0
void confirmDiscardChanges(std::function<void()> then)
{
    if (A().modified) {
        MsgBoxStr(394, ui::MB_OKCANCEL | ui::MB_ICONEXCLAMATION, [then](int r) {
            if (r != 1)   // IDOK
                return;
            A().modified = false;
            if (then)
                then();
        });
        return;
    }
    A().modified = false;
    if (then)
        then();
}

// 0x4B5010
void setSong(std::unique_ptr<med::Song> song)
{
    if (A().player)
        A().player->stop();
    std::unique_ptr<med::Song> old;
    {
        std::lock_guard<std::recursive_mutex> g(A().songLock);
        old = std::move(A().curSong);
        A().curSong = std::move(song);
    }
    old.reset();
    // EnableMenuItem 0x9C60 / 0x9C44: Save / Save As follow curSong (their
    // enabled handlers).
    commands::RefreshControl(40032);
    commands::RefreshControl(40004);
    if (med::Song* s = Song())
        s->setCurrentSubSong(0);
    OctaMEDWin::SetPlayTime(0, 0);
    AfterSongReplaced();
}

// 0x4B38B0
void setFollowFlag(bool on)
{
    if (!on || med::Config::getValue(2211)) {
        A().followFlag = on;
        if (!on)
            OctaMEDWin::OnUserMessage(med::MainMsg::RefreshPosition, 0, 0);
    }
}

// 0x4B3900
void notifyWindow6001(intptr_t lParam)
{
    ui::dispatch::InstrMsg(med::InstrWindow::InstrumentList, med::InstrMsg::ParamsChanged, 0, lParam);
}

// 0x4B3920
void setOption23020(bool on)
{
    if (A().midiIn) {
        try {
            A().midiIn->setActive(on);
        } catch (const med::OM_Error& e) {
            Report(e);
        }
    }
    commands::RefreshControl(40252);   // CheckMenuItem 0x9D3C
}

void openInputForClock(bool quiet)
{
    const med::MidiIn* in = A().midiIn.get();
    if (!in || in->isOpen() || !med::Config::getValue(med::cfg::MIDISettingsFollowClock))
        return;
    if (quiet && in->numDevs == 0)
        return;
    setOption23020(true);
}

// 0x4B3970
void setOption23796(bool on)
{
    A().midiInUseVelocity = on;
    commands::RefreshControl(40299);   // CheckMenuItem 0x9D6B
}

// 0x4B50C0
void setOption2612(bool on)
{
    bool failed = false;
    if (A().midiOut)
        failed = A().midiOut->setEnabled(on);
    commands::RefreshControl(40251);   // CheckMenuItem 0x9D3B
    if (failed)
        StatusMsg::ShowTimed(med::loadStr(297));
}

// 0x491C70 / 0x4BF310
med::Song* getCurrentSong()
{
    return Song();
}

// 0x433BB0
void updateCmdGroup()
{
    for (int id : {1064, 1066, 1071, 1067, 1069})   // dword_D4FB3C
        med::host().refreshControl(id);
}

// 0x434E40
void notifySongModified()
{
    if (!A().modified) {
        A().modified = true;
        OctaMEDWin::OnUserMessage(med::MainMsg::SongChanged, 0, 1);
    }
}

std::unique_ptr<med::Song> LoadSongFile(const std::string& path)
{
    try {
        return med::SongLoader::loadSongFile(path);
    } catch (const med::OM_Error& e) {
        Report(e);
    }
    return nullptr;
}

// 0x4477B0
std::string findDefaultSongPath()
{
    const std::filesystem::path p = med::getExecutableDir() / "default.med";
    std::error_code ec;
    return std::filesystem::exists(p, ec) ? p.string() : std::string();
}

// mru_updateMenu (0x4B8C60): the list moves newPath to the front; the File
// menu shows the first seven as "&n path" above Exit.
void UpdateMruMenu(const std::string& newPath)
{
    const std::vector<std::string> list = med::mru_update(1, newPath);
    std::vector<slint::SharedString> shown;
    for (size_t i = 0; i < list.size() && int(i) < med::MruMenuEntries; i++)
        shown.emplace_back(std::to_string(i + 1) + " " + list[i]);
    (*TheApp().ui)->global<Commands>().set_recent_files(std::make_shared<slint::VectorModel<slint::SharedString>>(shown));
}

} // namespace OctaMEDApp

// ============================================================================
// File
// ============================================================================

using namespace OctaMEDApp;

// 0x447D80
void app_newSong()
{
    confirmDiscardChanges([] {
        if (A().player)
            A().player->stop();
        setSong(std::make_unique<med::Song>(false));
        SongFile().clearFileName();
        SongFile().imported = false;
        TheApp().songPath.clear();
        const std::string def = findDefaultSongPath();
        if (def.empty()) {
            med::debugTrace("No default song found\n");
        } else {
            med::debugTrace("Trying to load default song (%s)\n", def.c_str());
            setSong(LoadSongFile(def));
            if (Song() && Song()->curSubSong)
                Song()->curSubSong->setName("");
            if (A().midiOut)
                A().midiOut->openForCurrentSong();
        }
        A().modified = false;
        AfterSongReplaced();
    });
}

// 0x447ED0
void app_openSongDialog()
{
    confirmDiscardChanges([] {
        RequestLoad(SongFile(), kModuleLoad, [] {
            if (A().player)
                A().player->stop();
            setSong(std::make_unique<med::Song>(false));
            const std::string path = SongFile().buildFullPath();
            setSong(LoadSongFile(path));
            SongFile().opened();
            TheApp().songPath = path;
            if (A().midiOut)
                A().midiOut->openForCurrentSong();
            UpdateMruMenu(path);
            AfterSongReplaced();
        });
    });
}

// 0x447B10. arg: 1 from File/Save (the file's own name), 0 after Save As;
// passed to the saver as MED did.
void app_saveSong(int arg)
{
    SongFileState& f = SongFile();
    med::Song* song = Song();
    if (f.fileName.empty() || !song)
        return;
#ifdef __EMSCRIPTEN__
    // Only /med is kept by the browser: a demo song is saved into Songs.
    if (f.dir.rfind(std::string(web::DataDir()) + "/", 0) != 0)
        f.setPath(std::string(web::SongsDir()) + "/" + f.fileName);
#endif
    const std::string path = f.buildFullPath();
    UpdateMruMenu(path);
    int target = 0;                // v1: 0 MMD, 1 SMF, 2 standalone exe
    bool saveSamples = false;      // v10
    bool allSubSongs = false;      // v11
    const int filter = f.filterIndex;
    if (f.saveType == 0) {
        switch (filter) {
        case 1: allSubSongs = true; saveSamples = true; break;
        case 2: allSubSongs = true; saveSamples = false; break;
        case 3: allSubSongs = false; saveSamples = true; break;
        case 4: allSubSongs = false; saveSamples = false; break;
        case 5: target = 1; break;
        case 6: target = 2; break;
        default: break;
        }
    } else if (f.saveType == 1) {
        switch (filter) {
        case 1: allSubSongs = true; saveSamples = true; break;
        case 2: allSubSongs = true; saveSamples = false; break;
        case 3: target = 1; break;
        case 4: target = 2; break;
        default: break;
        }
    }
    int32_t format = 0;   // v3
    switch (f.saveFormat) {
    case 0: format = 0; break;
    case 1: format = 65537; break;
    case 2: format = 65538; break;
    case 3: format = 65539; break;
    default: format = saveSamples; break;
    }
    med::ScopedStatus busy(med::loadStr(301));
    try {
        if (target == 1) {
            med::SmfWriter::saveSubSong(path, *song, *song->curSubSong);
            A().modified = false;
        } else if (target == 2) {
            const std::string tmp = med::makeTempFileName().string();
            med::MmdSaver::saveMMD3(*song, tmp, true, false, format != 0, f.saveOptionByte, arg);
            med::io_makeStandaloneExecutable(path, tmp);
            std::remove(tmp.c_str());
        } else {
            med::MmdSaver::saveMMD3(*song, path, saveSamples, allSubSongs, format != 0, f.saveOptionByte, arg);
            if (allSubSongs)
                A().modified = false;
        }
        TheApp().songPath = path;
#ifdef __EMSCRIPTEN__
        web::SyncFS();
        web::SetStatus("Saved " + f.fileName + " in this browser. Download song copies it to your computer.");
#endif
    } catch (const med::OM_Error& e) {
        Report(e);
    } catch (const med::MidiWriteError&) {
        SetStatus("Could not write " + path);
    }
    AfterSongReplaced();
}

// 0x449CB0. `saved` runs when MED's requester returned true.
void app_saveAsDialog(std::function<void()> saved)
{
    med::Song* song = Song();
    if (!song)
        return;
    const size_t n = song->subSongs.size();
    SongFileState& f = SongFile();
    f.setFlag1132();
    const std::string start = f.saveName();
    auto chosen = [n, saved](const std::string& path, int filter) {
        SongFileState& sf = SongFile();
        std::filesystem::path p(path);
        // GetSaveFileName's default extension: the chosen filter's.
        if (!p.has_extension()) {
            const FilterDesc* t = n > 1 ? kModuleSaveMulti : kModuleSaveSingle;
            const int count = n > 1 ? int(std::size(kModuleSaveMulti)) : int(std::size(kModuleSaveSingle));
            if (filter >= 1 && filter <= count)
                p += std::string(".") + t[filter - 1].pattern;
        }
        sf.setPath(p.string());
        sf.imported = false;
        sf.filterIndex = filter;
        sf.saveType = n <= 1 ? 1 : 0;
        if (saved)
            saved();
    };
    if (n > 1)
        files::Save(Filters(kModuleSaveMulti), start, 1, chosen);
    else
        files::Save(Filters(kModuleSaveSingle), start, 1, chosen);
}

// 0x449D10
void cmd_saveSong()
{
    if (!Song())
        return;
    if (!SongFile().fileName.empty() && !SongFile().imported)
        app_saveSong(1);
    else
        app_saveAsDialog([] { app_saveSong(0); });
}

#ifdef __EMSCRIPTEN__
void downloadSong()
{
    const SongFileState& f = SongFile();
    if (!Song())
        return;
    if (f.fileName.empty() || (A().modified && f.imported)) {
        cmd_saveSongAs();   // files::Save downloads it
        return;
    }
    if (A().modified)
        app_saveSong(1);
    web::Download(SongFile().buildFullPath());
}
#endif

// 0x449D70
void cmd_saveSongAs()
{
    app_saveAsDialog([] { app_saveSong(0); });
}

// 0x449A20: the song is loaded and its first sub-song merged into the
// current module (MED remembered the merged file as the module's file).
void cmd_mergeSongFile()
{
    confirmDiscardChanges([] {
        RequestLoad(SongFile(), kModuleLoad, [] {
            if (A().player)
                A().player->stop();
            std::unique_ptr<med::Song> src = LoadSongFile(SongFile().buildFullPath());
            if (src) {
                if (Song()) {
                    std::lock_guard<std::recursive_mutex> g(A().songLock);
                    Song()->mergeSubSongFromSong(std::move(src));
                } else {
                    setSong(std::move(src));
                }
            }
            if (A().midiOut)
                A().midiOut->openForCurrentSong();
            AfterSongReplaced();
        });
    });
}

// 0x449E20
void cmd_openRecentFile(int slot)
{
    const std::string entry = med::mru_getEntry(1, slot);
    if (entry.empty())
        return;
    openSongPath(entry, true);
}

// cmd_openRecentFile's body (0x449E20), for the recent files and the port's
// Open Demo Song (remember false: a demo is not added to the recent files).
void openSongPath(const std::string& entry, bool remember)
{
    confirmDiscardChanges([entry, remember] {
        // FileReq::setFileAndCheck (0x4618F0): the file must open.
        if (std::FILE* fp = std::fopen(entry.c_str(), "rb"))
            std::fclose(fp);
        else
            return;
        SongFile().setPath(entry);
        if (A().player)
            A().player->stop();
        setSong(std::make_unique<med::Song>(false));
        const std::string path = SongFile().buildFullPath();
        setSong(LoadSongFile(path));
        SongFile().opened();
        TheApp().songPath = path;
        if (A().midiOut)
            A().midiOut->openForCurrentSong();
        if (remember)
            UpdateMruMenu(path);
        AfterSongReplaced();
    });
}

// 0x448010
void cmd_quit()
{
    confirmDiscardChanges([] { TheApp().running = false; });   // PostQuitMessage(0)
}

// 0x448200
void cmd_loadInstrument()
{
    if (!Song())
        return;
    RequestLoad(InstrumentFile(), kInstrumentLoad, [] {
        med::Song* song = Song();
        if (!song)
            return;
        try {
            song->loadInstrumentFile(unsigned(song->curInstrument), InstrumentFile().buildFullPath(), false);
        } catch (const med::OM_Error& e) {
            Report(e);
        }
    });
}

// ============================================================================
// Edit / Insert / Delete
// ============================================================================

void cmd_splitBlock() { med::edit_splitBlock(); }                          // 0x4481E0
void cmd_joinBlocks() { med::edit_joinWithNextBlock(); }                   // 0x4481F0
void cmd_insertTrack() { med::edit_insertDeleteTrack(false, true); }       // 0x448260
void cmd_insertTrackAllBlocks() { med::edit_insertDeleteTrack(true, true); }   // 0x448280
void cmd_insertLine() { med::edit_insertLine(); }                          // 0x4482A0
void cmd_deleteTrack() { med::edit_insertDeleteTrack(false, false); }      // 0x448400
void cmd_deleteTrackAllBlocks() { med::edit_insertDeleteTrack(true, false); }  // 0x448420
void cmd_deleteLine() { med::edit_deleteLine(); }                          // 0x448440

// 0x4482B0: the current block into the playing sequence at its position.
void cmd_insertPlaySeqEntry()
{
    med::Song* song = Song();
    if (!song || !song->curSubSong)
        return;
    med::SubSong* ss = song->curSubSong;
    auto e = std::make_unique<med::PlaySeqEntry>();
    {
        std::lock_guard<std::recursive_mutex> g(ss->position.lock);
        e->value = ss->position.block;
        e->type = 0;
    }
    unsigned pos, pseq;
    {
        std::lock_guard<std::recursive_mutex> g(ss->position.lock);
        pos = unsigned(ss->position.playSeqPos);
    }
    {
        std::lock_guard<std::recursive_mutex> g(ss->position.lock);
        pseq = unsigned(ss->position.playSeq);
    }
    ss->insertPlaySeqEntry(std::move(e), pseq, pos);
}

// 0x448360
void cmd_deleteBlock()
{
    med::Song* song = Song();
    if (!song || !song->curSubSong)
        return;
    med::SubSong* ss = song->curSubSong;
    unsigned block;
    {
        std::lock_guard<std::recursive_mutex> g(ss->position.lock);
        block = unsigned(ss->position.block);
    }
    ss->deleteBlock(block);
}

// 0x4483B0
void cmd_deleteInstrument()
{
    if (med::Song* song = Song())
        song->deleteInstrument(song->curInstrument);
}

// 0x4483E0
void cmd_removeUnusedInstruments()
{
    if (med::Song* song = Song())
        song->removeUnusedInstruments(false);
}

// 0x449210
void cmd_compactInstruments()
{
    if (med::Song* song = Song())
        song->compactInstruments();
}

// 0x449DB0
void cmd_deleteLastBlock()
{
    med::Song* song = Song();
    if (song && song->curSubSong)
        song->curSubSong->deleteBlock(unsigned(song->curSubSong->blocks.size()) - 1);
}

namespace {

// 0x44B550 / 0x44B660: a new block of the current block's size (64 lines,
// the sub-song's tracks, one page when there is none).
std::unique_ptr<med::Block> NewBlockLikeCurrent(med::SubSong* ss)
{
    int tracks = ss->numTracks;
    int pages = 1;
    int lines;
    unsigned cur;
    {
        std::lock_guard<std::recursive_mutex> g(ss->position.lock);
        cur = unsigned(ss->position.block);
    }
    if (cur >= ss->blocks.size()) {
        lines = 64;
    } else {
        const med::Block& b = *ss->blocks[cur];
        tracks = b.numTracks;
        lines = b.numLines;
        pages = b.numCmdPages;
    }
    return std::make_unique<med::Block>(lines, tracks, pages);
}

} // namespace

// 0x44B550
void cmd_insertNewBlock()
{
    med::Song* song = Song();
    if (!song || !song->curSubSong)
        return;
    med::SubSong* ss = song->curSubSong;
    auto b = NewBlockLikeCurrent(ss);
    unsigned cur;
    {
        std::lock_guard<std::recursive_mutex> g(ss->position.lock);
        cur = unsigned(ss->position.block);
    }
    ss->insertBlock(std::move(b), cur);
}

// 0x44B660
void cmd_appendNewBlock()
{
    med::Song* song = Song();
    if (!song || !song->curSubSong)
        return;
    med::SubSong* ss = song->curSubSong;
    ss->appendBlock(NewBlockLikeCurrent(ss));
}

// 0x4490C0
void cmd_rotateRange()
{
    if (A().editOps)
        A().editOps->rotateRangeTracks();
}

void cmd_op44E640_0() { med::EditOps::makePortamentoSlide(false); }   // 0x449150
void cmd_op44E640_1() { med::EditOps::makePortamentoSlide(true); }    // 0x449170

// ============================================================================
// MIDI, options, toolbar
// ============================================================================

// 0x448D90
void cmd_toggleMidiOption20540()
{
    setOption2612(!(A().midiOut && A().midiOut->isEnabled()));
}

// 0x448DB0
void cmd_toggleOption23796()
{
    setOption23796(!A().midiInUseVelocity);
}

// 0x448DD0
void cmd_toggleOption23036()
{
    setOption23020(!(A().midiIn && A().midiIn->isOpen()));
}

// 0x449000 (symbols: sendMMCPlay = GM System On)
void cmd_midiReset1()
{
    if (A().midiOut)
        A().midiOut->sendGMSystemOn(true);
}

// 0x449020
void cmd_midiReset2()
{
    if (A().midiOut)
        A().midiOut->sendGMSystemOff(true);
}

void cmd_setOption1507On() { med::Config::set(1507, 1, false); }    // 0x449480
void cmd_setOption1507Off() { med::Config::set(1507, 0, false); }   // 0x4494A0

// 0x4498B0 / 0x4498E0 / 0x449910: the toolbar's check buttons (edit mode,
// spacing, chords): MED read TB_ISBUTTONCHECKED after the button toggled.
void cmd_toolbarOption1701() { med::Config::set(1701, !med::Config::getValue(1701), false); }
void cmd_toolbarOption1702() { med::Config::set(1702, !med::Config::getValue(1702), false); }
void cmd_toolbarOption1703() { med::Config::set(1703, !med::Config::getValue(1703), false); }

// 0x449940
void cmd_toolbarCombo1700(int sel)
{
    med::Config::set(1700, sel, true);
    OctaMEDWin::FocusMain();
}

// 0x44B4D0
void cmd_instrumentComboSelect(int sel)
{
    med::Song* song = Song();
    if (song && sel >= 0 && sel < med::MaxInstruments)
        song->setCurrentInstrument(sel);
    else if (sel < 0)
        OctaMEDWin::OnUserMessage(med::MainMsg::InstrumentsChanged, 0, 0);
    OctaMEDWin::FocusMain();
    // HighlifeEditWindow::showForCurrentInstrument(false) (0x44A0E0): the
    // instrument list's refresh (setCurrentInstrument's message) does it
    // (instr/HighlifeEditWindow.cpp).
}

// ============================================================================
// Play
// ============================================================================

namespace {

void Play(bool fromCursor, bool blockMode)
{
    med::Song* song = Song();
    if (!song || !A().player)
        return;
    try {
        A().player->play(song, fromCursor, blockMode, true, false);
    } catch (const med::OM_Error& e) {
        Report(e);
    }
}

} // namespace

void cmd_playSong() { Play(false, false); }   // 0x4497E0

// 0x449800
void cmd_playSongContinue()
{
    med::Player* p = A().player.get();
    if (!p)
        return;
    if (!p->playing || p->playPos.blockOnly)
        Play(true, false);
    else
        p->stop();
}

void cmd_playBlock() { Play(false, true); }   // 0x449840

// 0x449860
void cmd_playBlockToggle()
{
    med::Player* p = A().player.get();
    if (!p)
        return;
    if (p->playing && p->playPos.blockOnly == 1)
        p->stop();
    else
        Play(true, true);
}

// 0x4498A0
void cmd_stop()
{
    if (A().player)
        A().player->stop();
}

namespace {

// MIDI song position: `sixteenths` from the song's start. A sixteenth is 6
// clocks and a clock linesPerBeat / 4 ticks (MidiSync), so the place is
// that many ticks along the song's sequence at its ticks per line.
void seekSongPosition(med::Song* song, intptr_t sixteenths)
{
    med::SubSong* ss = song->curSubSong;
    if (!ss)
        return;
    const int64_t lpb = std::max<int64_t>(1, ss->tempo.linesPerBeat);
    const int64_t tpl = std::max<int64_t>(1, ss->tempo.ticksPerLine);
    const int64_t lines = int64_t(sixteenths) * 6 * lpb / 4 / tpl;
    med::PlayPosition p;
    p = ss->position;
    p.blockOnly = 0;
    p.command(0);   // song start
    for (int64_t i = 0; i < lines; i++)
        p.advanceLine(nullptr);
    ss->setPosition(p);
    med::host().notify(med::MainMsg::RefreshPosition);
}

} // namespace

void midiTransport(int kind, intptr_t songPosition)
{
    med::Player* p = A().player.get();
    med::Song* song = Song();
    if (!p || !song)
        return;
    using T = med::MidiSync::Transport;
    switch (T(kind)) {
    case T::Start:
        med::midiSync().armPhase();
        Play(false, false);   // from the song's start
        return;
    case T::Continue:
        if (p->playing)
            return;
        med::midiSync().armPhase();
        try {
            p->playFromPosition(song);
        } catch (const med::OM_Error& e) {
            Report(e);
        }
        return;
    case T::Stop:
        if (p->playing)
            p->stop();
        return;
    case T::SongPosition:
        if (!p->playing)   // the spec: only while stopped
            seekSongPosition(song, songPosition);
        return;
    }
}

// ============================================================================
// Help
// ============================================================================

// 0x44A040: <exe dir>htm\MED.chm.
std::string app_getHelpFilePath()
{
    return (med::getExecutableDir() / "htm" / "MED.chm").string();
}

namespace {

// MED's help files (htm\*.chm, *.htm) as the port ships them: the CHMs
// converted to HTML, and MED's own HTML pages, in help/ beside the program
// (app/data/help; the web build serves them beside the page).
const char* HelpPage(const std::string& file)
{
    std::string f = file;
    for (char& c : f)
        c = char(std::tolower(static_cast<unsigned char>(c)));
    if (f == "med.chm") return "main/index.html";
    if (f == "highlifeins.chm") return "highlife-instruments/highlifeins.html";
    if (f == "highlifehelp.chm") return "highlife/HighLifeHelp.html";
    if (f == "vstihost.chm") return "vsti-host/VSTiHost.html";
    if (f == "vstefx.chm") return "vst-effects/vstefx.html";
    if (f == "faq.chm") return "faq/getstarted.htm";
    return nullptr;
}

// ShellExecute("open", file) / HtmlHelp: the page in the system's browser
// (Slint has no web view), a new tab on the web.
void OpenHelp(const std::string& file)
{
    std::string rel;
    if (const char* page = HelpPage(file))
        rel = page;
    else if (file.size() > 4 && file.compare(file.size() - 4, 4, ".htm") == 0)
        rel = "htm/" + file;   // MED's own pages (shortcuts, ASIO, DSK ...)
    else {
        StatusMsg::ShowTimed("This help file is not available: " + file);
        return;
    }
#ifdef __EMSCRIPTEN__
    const std::string url = "help/" + rel;
#else
    std::error_code ec;
    const std::filesystem::path p = med::getExecutableDir() / "help" / std::filesystem::path(rel);
    if (!std::filesystem::exists(p, ec)) {
        StatusMsg::ShowTimed("Help file not found: " + p.string());
        return;
    }
    // a file URL: forward slashes, spaces escaped
    std::string path = std::filesystem::absolute(p, ec).generic_string();
    std::string url = "file://";
    if (!path.empty() && path[0] != '/')
        url += '/';   // file:///C:/...
    for (char c : path)
        url += c == ' ' ? std::string("%20") : std::string(1, c);
#endif
    if (!SDL_OpenURL(url.c_str()))
        StatusMsg::ShowTimed(SDL_GetError());
}

} // namespace

// 0x44A3C0 .. 0x44B2A0: <exe dir>\htm\<file>, here help/ (OpenHelp).
void cmd_openHelpFile(const char* file)
{
    OpenHelp(file);
}

// 0x44B480: HtmlHelp(MED.chm).
void cmd_helpContents()
{
    OpenHelp("MED.chm");
}

} // namespace mainwin
