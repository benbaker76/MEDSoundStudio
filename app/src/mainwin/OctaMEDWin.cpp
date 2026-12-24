#include "mainwin/OctaMEDWin.h"

#include "App.h"
#include "Commands.h"
#include "LangStrings.h"
#include "dialogs/MessageBox.h"
#include "mainwin/OctaMEDApp.h"
#include "mainwin/StatusMsg.h"
#include "ui/HostEvents.h"
#include "ui/PopupMenu.h"

#include <med/AppState.h>
#include <med/BlockEdit.h>
#include <med/Config.h>
#include <med/EditOps.h>
#include <med/InstrPool.h>
#include <med/MidiOut.h>
#include <med/Player.h>
#include <med/ProgKeys.h>
#include <med/Song.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <vector>

namespace mainwin::OctaMEDWin {

namespace {

med::AppState& A() { return med::app(); }
med::Song* Song() { return A().curSong.get(); }

MainWindow& Ui() { return **TheApp().ui; }

// sprintf_s into MED's buffers (sub_4DEB80).
template <typename... Args>
std::string Fmt(const std::string& fmt, Args... args)
{
    char buf[256];
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-nonliteral"
#pragma GCC diagnostic ignored "-Wformat-security"
#endif
    std::snprintf(buf, sizeof buf, fmt.c_str(), args...);
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
    return buf;
}

// ---- the play clock: OctaMEDWin+928 minutes, +932 seconds, +936 start, +940 timer
long g_playMin = 0;
long g_playSec = 0;
uint64_t g_playStart = 0;

slint::Timer& PlayTimer()
{
    static slint::Timer t;
    return t;
}

// The toolbar's play buttons (0x8110: TB_CHECKBUTTON 0x9C5C / 0x9C9B).
intptr_t g_playState = 0;

// OctaMEDWin+944 (cfg 2501 at creation): the status bar counts lines from 1.
bool g_lineFromOne = false;

// The status bar's parts: OctaMEDWin+900 widths (logical px), the cache
// g_statusPartCache 0xDC9C78 {a, b, format index}.
constexpr int kParts = 7;
constexpr std::array<int, kParts> kPartWidth = {90, 100, 110, 200, 90, 90, 130};
struct PartCache {
    long a = -1, b = -1;
    int format = -1;
};
std::array<PartCache, kParts> g_partCache;
std::array<std::string, kParts> g_partText;

// SubSong::updatePositionDisplay's globals (0xDC09C4..0xDC09E0).
int g_dispLastSectionPos = 0;
size_t g_dispNumSections = 0;
int g_dispLastPlaySeqPos = 0;
size_t g_dispPlaySeqLength = 0;
size_t g_dispNumPlaySeqs = 0;
int g_dispLastPlaySeq = 0;
int g_dispLastBlock = 0;
size_t g_dispNumBlocks = 0;

// SendMessage(mainWnd, WM_COMMAND, id).
void Command(int id)
{
    commands::Run(id);
}

// 0x4AB750 editStepLines / 0x4AB7B0: the lines the cursor moves after an
// entry (cfg 1702 spacing on: cfg 1708 lines, stopping at a multiple of
// it when cfg 1710 is set), forwards and backwards. ui-tracker's
// functions; the keyboard handler's copies.
int StepLinesDown(int line)
{
    if (!med::Config::getValue(1702))
        return 1;
    const int step = med::Config::getValue(1708);
    int n = 0;
    int left = step;
    if (step) {
        do {
            --left;
            ++n;
            ++line;
        } while ((!med::Config::getValue(1710) || line % step) && left);
    }
    return n;
}

int StepLinesUp(int line)
{
    if (!med::Config::getValue(1702))
        return 1;
    const int step = med::Config::getValue(1708);
    int n = 0;
    int left = step;
    if (step) {
        do {
            --left;
            ++n;
            --line;
        } while ((!med::Config::getValue(1710) || line % step) && left);
    }
    return n;
}

// The track switches: TrackerWin's (headers redrawn), else the player's.
void SetTrackOn(int track, bool on)
{
    if (auto& f = ui::Tracker().setTrackOn)
        f(track, on);
    else if (A().player)
        A().player->setTrackEnabled(track, on);
}

bool TrackOn(int track)
{
    return A().player && A().player->isTrackEnabled(track);
}

// 0x471125: programmable key `key`: Ctrl grabs it from the cursor, else applies it.
bool ProgKey(int key, bool ctrl)
{
    if (!A().progKeys)
        return true;
    if (ctrl)
        med::progKeysGrabFromCursor(key);
    else if (A().progKeys)
        A().progKeys->apply(key);
    return true;
}

// The cursor moved: the player follows, the views redraw (0x470EC8).
bool PositionMoved()
{
    if (A().player)
        A().player->syncPlayPosition();
    SendMain(med::MainMsg::RefreshPosition);
    return true;
}

// Up / Down without Ctrl or Shift: one step (playing the line first when
// cfg 1707 is set).
bool StepCursor(bool down)
{
    med::Song* song = Song();
    med::SubSong* ss = song->curSubSong;
    {
        std::lock_guard<std::recursive_mutex> g(ss->position.lock);
        if (med::Config::getValue(1707) && A().player)
            A().player->playBlockLine(song, unsigned(ss->getCurrentBlockIndex()), ss->getCurrentLine());
        med::PlayPosition p(ss->position);
        if (down)
            p.addLines(StepLinesDown(ss->getCurrentLine()));
        else
            p.subLines(StepLinesUp(ss->getCurrentLine()));
        ss->setPosition(p);
    }
    return PositionMoved();
}

// The instrument combo box's text for instrument i: its name, or
// <unnamed> (364) when it has a sample, <empty> (365) when not.
std::string InstrumentText(int i)
{
    med::Song* song = Song();
    if (!song)
        return med::loadStr(365);
    const med::Instrument* ins = song->instrument(unsigned(i));
    if (ins && !ins->name.empty())
        return ins->name;
    return med::loadStr(song->samples[size_t(i)] ? 364 : 365);
}

std::string g_instrumentEditText;   // the combo box's edit field (GetWindowText, 41 chars)

void SetPlayButtons(intptr_t state)
{
    g_playState = state;
    commands::RefreshControl(40028);
    commands::RefreshControl(40091);
}

} // namespace

// ============================================================================
// Creation
// ============================================================================

// 0x4B9640 (what is not Win32 window creation).
void Create()
{
    g_lineFromOne = med::Config::getValue(2501) != 0;
    MainWindow& ui = Ui();
    // The octave combo box: strings 708, 709, 351..358; cfg 1700.
    std::vector<slint::SharedString> oct;
    for (int id : {708, 709, 351, 352, 353, 354, 355, 356, 357, 358})
        oct.emplace_back(med::loadStr(id));
    ui.set_octaves(std::make_shared<slint::VectorModel<slint::SharedString>>(oct));
    SetComboSel(med::Config::getValue(1700));
    ui.on_octave_selected([](int o) { cmd_toolbarCombo1700(o); });
    // The instrument combo box (0x9CAA) and its edit field.
    ui.on_instrument_selected([](int i) { cmd_instrumentComboSelect(i); });
    ui.on_instrument_name_edited([](slint::SharedString text, bool cancel) {
        g_instrumentEditText = std::string(text.data(), text.size()).substr(0, 41);
        OnUserMessage(med::MainMsg::InstrumentNameEdited, cancel ? 1 : 0, 0);   // editSubclassProc 0x4B3C10
    });
    // Tooltips 361..363.
    ui.set_octave_tip(slint::SharedString(med::loadStr(361)));
    ui.set_instrument_number_tip(slint::SharedString(med::loadStr(362)));
    ui.set_instrument_name_tip(slint::SharedString(med::loadStr(363)));
    // The keys the views pass on (WM_KEYDOWN reaching the main window).
    ui.on_main_key_pressed([](const slint::private_api::KeyEvent& e) {
        editor::Key k;
        k.text = std::string(e.text.data(), e.text.size());
        k.control = e.modifiers.control;
        k.shift = e.modifiers.shift;
        k.alt = e.modifiers.alt;
        k.repeat = e.repeat;
        const bool used = KeyDown(k);
        if (used)
            TheApp().dirty = true;
        return used;
    });
    ui.on_main_key_released([](const slint::private_api::KeyEvent& e) {
        editor::Key k;
        k.text = std::string(e.text.data(), e.text.size());
        k.control = e.modifiers.control;
        k.shift = e.modifiers.shift;
        k.alt = e.modifiers.alt;
        return KeyUp(k);
    });
    OctaMEDApp::UpdateMruMenu("");   // mru_updateMenu(wnd, 1, 0)
    SetPlayTime(0, 0);
    for (auto& c : g_partCache)
        c = PartCache{};
    SendMain(med::MainMsg::SongChanged, 0, 0);
}

// ============================================================================
// onUserMessage
// ============================================================================

void SendMain(med::MainMsg msg, uintptr_t wParam, intptr_t lParam)
{
    OnUserMessage(msg, wParam, lParam);
    ui::dispatch::MainMsg(msg, wParam, lParam);
}

// 0x4B7960. The TrackerWin's parts of these messages (syncToSubSong,
// refreshTrackHeader, reapplySettings, TrackPropsWin::updateTrack) are
// ui-tracker's subscriptions.
void OnUserMessage(med::MainMsg msg, uintptr_t wParam, intptr_t lParam)
{
    med::AppState& a = A();
    TheApp().dirty = true;
    switch (msg) {
    case med::MainMsg::RefreshPosition:   // 0x8100 (MED dropped the queued duplicates)
        a.refreshPending = 0;
        if (med::Song* s = Song(); s && s->curSubSong)
            UpdatePositionDisplay(*s->curSubSong, false);
        UpdateStatusBar();
        return;
    case med::MainMsg::SongChanged:   // 0x8101
        if (med::Song* s = Song(); s && s->curSubSong) {
            med::SubSong* ss = s->curSubSong;
            UpdatePositionDisplay(*ss, true);
            if (const med::Block* b = ss->getCurrentBlock(); b && a.edit.track >= b->numTracks)
                med::host().setCurrentTrack(b->numTracks - 1);
        }
        UpdateStatusBar();
        commands::RefreshStates();
        if (lParam)
            return;
        [[fallthrough]];
    case med::MainMsg::TitleChanged:   // 0x8103
        if (med::Song* s = Song(); s && s->curSubSong)
            UpdateTitle(s->curSubSong->name.c_str());
        else
            UpdateTitle(nullptr);
        return;
    case med::MainMsg::DebugText:   // 0x8102
        SetStatus(Fmt(std::string("wp %lx lp %lx"), (unsigned long)wParam, (unsigned long)lParam));
        return;
    case med::MainMsg::InstrumentsChanged:   // 0x8104
        UpdateInstrumentLabels();
        return;
    case med::MainMsg::InstrumentChanged: {   // 0x8105
        if (Song() && wParam < size_t(med::MaxInstruments)) {
            const int i = int(wParam);
            auto names = Ui().get_instrument_names();
            if (names && size_t(i) < names->row_count()) {
                char num[8];
                std::snprintf(num, sizeof num, "%02X: ", unsigned(i + 1));
                auto* vm = dynamic_cast<slint::VectorModel<slint::SharedString>*>(names.get());
                if (vm)
                    vm->set_row_data(size_t(i), slint::SharedString(num + InstrumentText(i)));
            }
            if (Song()->curInstrument == i)
                Ui().set_instrument_name_text(slint::SharedString(InstrumentText(i)));
            OctaMEDApp::notifyWindow6001(intptr_t(i));
        }
        if (lParam)
            UpdateInstrumentLabels();
        return;
    }
    case med::MainMsg::InstrumentNameEdited:   // 0x8106: Enter (0) / Esc (1) in the edit field
        if (!wParam && Song()) {
            med::Song* s = Song();
            if (med::Config::getValue(2502)) {
                // InstrPool::loadByName is true when it failed.
                if (a.instrPool && a.instrPool->loadByName(s, s->curInstrument, g_instrumentEditText, false))
                    Ui().set_instrument_name_text(slint::SharedString(InstrumentText(s->curInstrument)));
                else if (med::Instrument* ins = s->instrument(unsigned(s->curInstrument)))
                    ins->setName(g_instrumentEditText);
            }
        }
        FocusMain();
        return;
    case med::MainMsg::TrackMute:   // 0x8107
        if (a.player)
            a.player->setTrackEnabled(int(wParam), lParam != 0);
        return;
    case med::MainMsg::StatusRefresh:   // 0x8108
        if (med::Song* s = Song(); s && s->curSubSong)
            UpdatePositionDisplay(*s->curSubSong, true);
        UpdateStatusBar();
        return;
    case med::MainMsg::SetCursor:   // 0x8109
        if (Song())
            SetCursorPos(int(lParam), int(wParam));
        return;
    case med::MainMsg::RefreshControl:   // 0x810C
        commands::RefreshControl(int(lParam));
        ui::dispatch::RefreshControl(int(lParam), false);
        return;
    case med::MainMsg::TrackHeader:   // 0x810D: the header is the tracker's; 0x50B re-read
        ui::dispatch::RefreshControl(0x50B, true);
        return;
    case med::MainMsg::ErrorText: {   // 0x810F: MessageBox(text, string 284)
        const char* text = reinterpret_cast<const char*>(lParam);
        ui::MessageBox(text ? text : "", med::loadStr(284));
        return;
    }
    case med::MainMsg::PlayState:   // 0x8110 (lParam 0 stopped, 1 block, 2 song)
        SetPlayButtons(lParam);
        // Player::play / stop started and stopped the clock (startPlayTimer /
        // stopPlayTimer); here the notification does.
        if (lParam)
            StartPlayTimer();
        else
            StopPlayTimer();
        commands::RefreshStates();
        return;
    case med::MainMsg::LoadSong: {   // 0x8112: the file named on the command line
        const char* path = reinterpret_cast<const char*>(lParam);
        OctaMEDApp::setSong(OctaMEDApp::LoadSongFile(path ? path : ""));
        if (a.midiOut)
            a.midiOut->openForCurrentSong();
        return;
    }
    case med::MainMsg::MidiNoteInput:   // 0x8113
        OnMidiInput(uint32_t(lParam));
        return;
    case med::MainMsg::MidiTransport:   // the port's (MIDI clock in)
        midiTransport(int(wParam), lParam);
        return;
    case med::MainMsg::LoadDefaultSong: {   // 0x8114
        const std::string def = OctaMEDApp::findDefaultSongPath();
        if (def.empty())
            return;
        med::debugTrace("Trying to load default song (%s)\n", def.c_str());
        OctaMEDApp::setSong(OctaMEDApp::LoadSongFile(def));
        if (Song() && Song()->curSubSong)
            Song()->curSubSong->setName("");
        if (a.midiOut)
            a.midiOut->openForCurrentSong();
        return;
    }
    default:
        return;
    }
}

// ============================================================================
// Title, toolbar, status bar
// ============================================================================

// 0x4B6310 (string 3, the unregistered title, is gone with the licensing).
void UpdateTitle(const char* songName)
{
    const std::string version = A().versionShort.empty() ? std::string(MED_VERSION) : A().versionShort;
    // (the string tables write the name "MED SoundStudio": tools/gen_ui.py)
    const std::string fmt = med::loadStr(2);
    const std::string title = songName ? Fmt(fmt, songName, version.c_str())
                                       : Fmt(fmt, med::loadStr(4).c_str(), version.c_str());
    Ui().set_window_title(slint::SharedString(title));
}

// 0x8104 / 0x8105 LABEL_30: the instrument number (0x9CA9, "%02lX") and the
// instrument's description (0x9CAC: MIDI port / channel / bank / preset,
// sample format and length, synth or hybrid).
void UpdateInstrumentLabels()
{
    med::Song* song = Song();
    const int cur = song ? song->curInstrument : 0;
    Ui().set_instrument_number(slint::SharedString(Fmt(std::string("%02lX"), long(cur + 1))));
    std::string info;
    if (song) {
        const med::Instrument& ins = song->instruments[size_t(cur)];
        if (ins.type == med::InstrumentType::Midi) {
            info = Fmt(med::loadStr(366), long(ins.outputPort), long(ins.midiChannel), long(ins.midiBank),
                       long(ins.midiProgram));
        } else if (const med::Sample* smp = song->samples[size_t(cur)].get()) {
            const long bits = 8 * (smp->is16Bit != 0) + 8;
            const med::SampleData* d = smp->data.get();
            if (ins.type == med::InstrumentType::Synth) {
                if (d && d->length)
                    info = Fmt(med::loadStr(368), int(d->numChannels != 2 ? 'M' : 'S'), bits, long(d->length));
                else
                    info = med::loadStr(369);
            } else {
                const std::string ch = med::loadStr(d && d->numChannels == 2 ? 414 : 413);
                info = Fmt(med::loadStr(367), ch.c_str(), bits, long(d ? d->length : 0));
            }
        }
    }
    // MED left the field blank for an empty slot; the port says so
    Ui().set_instrument_info_empty(info.empty());
    Ui().set_instrument_info(slint::SharedString(info.empty() ? std::string("Empty") : info));
    Ui().set_current_instrument(cur);   // CB_SETCURSEL
    Ui().set_instrument_name_text(slint::SharedString(InstrumentText(cur)));
}

void UpdateInstrumentList()
{
    std::vector<slint::SharedString> names;
    for (int i = 0; i < med::MaxInstruments; i++) {
        char num[8];
        std::snprintf(num, sizeof num, "%02X: ", unsigned(i + 1));
        names.emplace_back(num + InstrumentText(i));
    }
    Ui().set_instrument_names(std::make_shared<slint::VectorModel<slint::SharedString>>(names));
    UpdateInstrumentLabels();
}

// 0x4B3EE0
void SetComboSel(int index)
{
    Ui().set_octave(index);
}

// 0x4B3F00. The part's width decides the format (GetTextExtentPoint32 on
// the status bar's font; here the font's average advance).
void SetStatusPart(long a, long b, const char* name, bool force, int part)
{
    if (part < 0 || part >= kParts)
        return;
    std::string text;
    int format = 0;
    for (int i = 0; i < 4; i++) {
        format = i + 1;
        text = Fmt(med::loadStr(314 + part * 4 + i), a, b, name ? name : "");
        if (int(text.size()) * 7 + 8 <= kPartWidth[size_t(part)])
            break;
    }
    PartCache& c = g_partCache[size_t(part)];
    if (a != c.a || b != c.b || format != c.format || force || g_partText[size_t(part)] != text) {
        g_partText[size_t(part)] = text;
        c = {a, b, format};
        std::vector<slint::SharedString> v;
        for (const auto& t : g_partText)
            v.emplace_back(t);
        Ui().set_status_parts(std::make_shared<slint::VectorModel<slint::SharedString>>(v));
    }
}

// 0x4B76B0
void UpdateStatusBar()
{
    med::Song* song = Song();
    if (!song || !song->curSubSong) {
        for (int i = 0; i < kParts; i++)
            SetStatusPart(0, 0, nullptr, true, i), g_partText[size_t(i)].clear();
        Ui().set_status_parts(std::make_shared<slint::VectorModel<slint::SharedString>>(
            std::vector<slint::SharedString>(kParts)));
        return;
    }
    med::SubSong* ss = song->curSubSong;
    SetStatusPart(song->curSubSongIndex + 1, long(song->subSongs.size()), nullptr, false, 0);
    std::lock_guard<std::recursive_mutex> g(ss->position.lock);
    const med::PlayPosition& p = ss->position;
    SetStatusPart(p.sectionPos + 1, long(ss->sections.size()), nullptr, false, 1);
    const size_t pseq = size_t(p.playSeq);
    const long pseqLen = pseq < ss->playSeqs.size() ? long(ss->playSeqs[pseq]->entries.size()) : 0;
    SetStatusPart(p.playSeqPos + 1, pseqLen, nullptr, false, 2);
    med::Block* b = ss->getCurrentBlock();
    const char* bname = b ? b->name.c_str() : "";
    SetStatusPart(p.block + 1, long(ss->blocks.size()), bname, true, 3);
    if (b) {
        SetStatusPart(p.line + (g_lineFromOne ? 1 : 0), b->numLines, nullptr, false, 4);
        SetStatusPart(A().edit.track + 1, b->numTracks, nullptr, false, 5);
        SetStatusPart(A().edit.cmdPage + 1, b->numCmdPages, nullptr, false, 6);
    }
    SetComboSel(med::Config::getValue(1700));
}

// 0x4B42D0: "%02ld:%02ld" in the play time label (0x74).
void UpdatePlayTime()
{
    Ui().set_status_time(slint::SharedString(Fmt(std::string("%02ld:%02ld"), g_playMin, g_playSec)));
}

void SetPlayTime(long minutes, long seconds)
{
    g_playMin = minutes;
    g_playSec = seconds;
    UpdatePlayTime();
}

// 0x4B4C50: GetTickCount, a 150 ms timer running playTimeTimerProc (0x4B4BE0).
void StartPlayTimer()
{
    if (PlayTimer().running())
        return;
    g_playStart = SDL_GetTicks();
    PlayTimer().start(slint::TimerMode::Repeated, std::chrono::milliseconds(150), [] {
        // 0x4B4BE0
        const uint64_t s = (SDL_GetTicks() - g_playStart) / 1000;
        const long min = long(s / 60), sec = long(s % 60);
        if (min != g_playMin || sec != g_playSec)
            SetPlayTime(min, sec);
    });
}

// 0x4B42B0
void StopPlayTimer()
{
    PlayTimer().stop();
}

// ============================================================================
// SubSong::updatePositionDisplay (0x440300)
// ============================================================================

void UpdatePositionDisplay(med::SubSong& ss, bool force)
{
    std::lock_guard<std::recursive_mutex> g(ss.position.lock);
    med::PlayPosition& p = ss.position;
    auto refresh = [](int id) { med::host().refreshControl(id); };
    if (force) {
        for (int id : {1082, 1088, 1083, 1106, 1119, 1118, 1120})   // dword_D4FCFC
            refresh(id);
    } else {
        // TODO(integration): MED called BlockListDlg / PlaySeqDlg /
        // SectionSeqDlg::refresh(pos) (0x48DE60 / 0x48D3F0 / 0x48DA90, ui-dlg-song:
        // the list's selection and their button states); here their lists'
        // control ids are refreshed.
        if (g_dispNumBlocks == ss.blocks.size()) {
            if (g_dispLastBlock != p.block) {
                refresh(1119);
                refresh(1118);
                refresh(1120);
            }
        } else {
            refresh(1119);
        }
        if (g_dispLastPlaySeq == p.playSeq && g_dispNumPlaySeqs == ss.playSeqs.size()) {
            med::PlaySeq* ps = ss.getCurrentPlaySeq();
            const size_t len = ps ? ps->entries.size() : 0;
            if (g_dispPlaySeqLength == len && g_dispNumBlocks == ss.blocks.size()) {
                if (g_dispLastPlaySeqPos != p.getPlaySeqPos()) {
                    refresh(1082);
                    refresh(1095);
                    refresh(1096);
                }
            } else {
                refresh(1082);
            }
        } else {
            refresh(1082);
            refresh(1088);
            refresh(1083);
        }
        if (g_dispNumSections == ss.sections.size() && g_dispNumPlaySeqs == ss.playSeqs.size()) {
            if (g_dispLastSectionPos != p.sectionPos) {
                refresh(1106);
                refresh(1105);
                refresh(1107);
            }
        } else {
            refresh(1106);
        }
    }
    g_dispLastBlock = p.block;
    g_dispLastPlaySeq = p.playSeq;
    const size_t pseq = size_t(p.playSeq);
    g_dispPlaySeqLength = pseq < ss.playSeqs.size() ? ss.playSeqs[pseq]->entries.size() : 0;
    g_dispLastPlaySeqPos = p.playSeqPos;
    g_dispLastSectionPos = p.sectionPos;
    g_dispNumSections = ss.sections.size();
    g_dispNumPlaySeqs = ss.playSeqs.size();
    g_dispNumBlocks = ss.blocks.size();
}

// 0x457950
void PumpMessagesAndRefresh()
{
    med::Player* pl = A().player.get();
    if (pl && pl->playingSong && pl->playingSong->curSubSong)
        pl->playingSong->curSubSong->setPosition(pl->playPos);
    SendMain(med::MainMsg::RefreshPosition);
}

// ============================================================================
// Keyboard
// ============================================================================

// 0x470C00 (MED's code reaches here once the tracker's windows passed the
// key on). Its cases Hex-Rays cut out as functions: 0x4712ED Backspace,
// 0x4712CD Tab, 0x4710A1 / 0x4710DC Shift+Left / Right, 0x471118 F1,
// 0x471163 / 0x4711A9 F2 / F3 (octave), 0x4711F3 F4, 0x471205 F5..F8,
// 0x4712A8 F9..F12 (the programmable keys with Shift). GetKeyState(VK_LCONTROL) for Up / Down is Ctrl here.
bool HandleKey(int vk, bool shift, bool ctrl, bool alt)
{
    med::AppState& a = A();
    if (vk == 0x1B) {   // Esc: chords (Shift) / edit mode
        med::Config::toggle(shift ? 1703 : 1701);
        commands::RefreshStates();
        return true;
    }
    if (vk == 0xC0) {   // `: spacing
        med::debugTrace("Spacing toggle\n");
        med::Config::toggle(1702);
        commands::RefreshStates();
        return true;
    }
    med::Song* song = Song();
    if (!song || !song->curSubSong)
        return false;
    med::SubSong* ss = song->curSubSong;
    const int cur = song->curInstrument;
    med::EditOps* ops = a.editOps.get();
    switch (vk) {
    case 0x08:   // Backspace (0x4712ED): edit mode only
        if (!med::Config::getValue(1701))
            return true;
        if (ctrl)
            med::edit_insertDeleteTrack(false, shift);
        else
            med::edit_insertDeleteLineInTrack(!shift);
        return true;
    case 0x09:   // Tab (0x4712CD)
        UpdateCmdPageDisplay();
        return true;
    case 0x20:   // Space: the transport
        if (ctrl) {
            if (shift)
                Command(40089);   // Play Song
            else if (alt)
                Command(40030);   // Play Block
            else
                Command(40091);   // Continue Block
        } else {
            Command(shift ? 40028 : 40029);   // Continue Song / Stop
        }
        return true;
    case 0x25:   // Left (0x4710A1)
        if (!shift)
            return true;
        if (cur > 0)
            song->setCurrentInstrument(cur - 1);
        return true;
    case 0x27:   // Right (0x4710DC)
        if (!shift)
            return true;
        if (cur < 0x3E)
            song->setCurrentInstrument(cur + 1);
        return true;
    case 0x26:   // Up
        if (ctrl)
            ss->positionCommand(2);   // first block
        else if (shift)
            ss->positionCommand(3);   // previous block
        else
            return StepCursor(false);
        return PositionMoved();
    case 0x28:   // Down
        if (ctrl)
            ss->positionCommand(5);   // last block
        else if (shift)
            ss->positionCommand(4);   // next block
        else
            return StepCursor(true);
        return PositionMoved();
    case 0x2E:   // Delete: the range operation when a range is marked
        if (!a.edit.rangeMarked)
            return false;
        if (ops)
            ops->rangeOperation();
        return true;
    case 'A':
        if (!ctrl)
            return false;
        if (shift) {
            med::Config::toggle(1706);
            med::Config::set(1705, med::Config::getValue(1706) == 0, false);
        } else {
            med::Config::toggle(1704);
        }
        return true;
    case 'B':
        if (!ctrl)
            return false;
        if (shift) {
            if (auto& f = ui::Tracker().toggleSelectAll)
                f();
        } else if (auto& f = ui::Tracker().toggleSelectTrack) {
            f();
        }
        return true;
    case 'C':
        if (!ctrl)
            return false;
        if (ops) {
            if (shift)
                ops->copyBlock();
            else if (a.edit.rangeMarked)
                ops->copyRange();
            else
                ops->copyTrack();
        }
        return true;
    case 'D':
        if (!ctrl)
            return false;
        Command(shift ? 40249 : 40064);   // Delete Last Block / Current Block
        return true;
    case 'F':
        if (!ctrl)
            return false;
        Command(40079);   // Find and Replace
        return true;
    case 'G':
        if (!ctrl)
            return false;
        Command(shift ? 40073 : 40071);   // Delete Unused Instruments / Instrument
        return true;
    case 'I':
        if (!ctrl)
            return false;
        Command(shift ? 40084 : 40059);   // New Block after Last / New Block
        return true;
    case 'J':
        if (!ctrl)
            return false;
        if (shift)
            med::edit_splitBlock();
        else
            med::edit_joinWithNextBlock();
        return true;
    case 'K':
        if (!ctrl)
            return false;
        if (ops)
            ops->eraseFromCursor(shift);
        return true;
    case 'N':
        if (!ctrl)
            return false;
        Command(40033);
        return true;
    case 'O':
        if (!ctrl)
            return false;
        Command(40031);
        return true;
    case 'S':
        if (!ctrl)
            return false;
        Command(40032);
        return true;
    case 'T':
        if (!ctrl)
            return false;
        med::EditOps::makePortamentoSlide(shift);
        return true;
    case 'V':
        if (!ctrl)
            return false;
        if (ops) {
            if (shift)
                ops->pasteBlock();
            else
                ops->pasteRange();
        }
        return true;
    case 'W':
        if (!ctrl)
            return false;
        med::Config::toggle(1707);
        return true;
    case 'X':
        if (!ctrl)
            return false;
        if (ops) {
            if (shift)
                ops->cutBlock();
            else if (a.edit.rangeMarked)
                ops->cutRange();
            else
                ops->cutTrack();
        }
        return true;
    case 0x60: case 0x61: case 0x62: case 0x63: case 0x64:
    case 0x65: case 0x66: case 0x67: case 0x68: case 0x69: {   // numeric keypad 0..9
        if (ctrl) {
            const int t = vk == 0x60 ? 9 : vk - 0x61;   // 0 is track 10
            SetTrackOn(t, !TrackOn(t));
            return true;
        }
        // The current instrument's high hex digit with this one; pressing
        // 1..6 again on the same instrument gives A..F.
        int n = ((cur + 1) & 0xF0) | (vk - 0x60);
        if (n < 1)
            n = 0x10;
        if (cur == n - 1 && unsigned(vk - 0x61) <= 5)
            n += 9;
        song->setCurrentInstrument(n - 1);
        return true;
    }
    case 0x6A:   // keypad *
        if (ctrl) {
            SetTrackOn(a.edit.track, !TrackOn(a.edit.track));
        } else if (const med::Block* b = ss->getCurrentBlock()) {
            const int instr = b->effectiveInstr(ss->getCurrentLine(), a.edit.track);
            if (instr)
                song->setCurrentInstrument(instr - 1);
        }
        return true;
    case 0x6B:   // keypad +
        if (ctrl) {
            if (shift)
                song->selectNextUsedInstrument();
            else if (auto& f = ui::Tracker().setAllTracksOn)
                f(true);
            else
                for (int t = 0; t < med::MaxTracks; t++)
                    SetTrackOn(t, true);
        } else if (shift) {
            song->setCurrentInstrument(std::min(cur + 0x10, 0x3E));
        } else if (cur < 0x3E) {
            song->setCurrentInstrument(cur + 1);
        }
        return true;
    case 0x6D:   // keypad -
        if (ctrl) {
            if (shift)
                song->selectPrevUsedInstrument();
            else if (auto& f = ui::Tracker().setAllTracksOn)
                f(false);
            else
                for (int t = 0; t < med::MaxTracks; t++)
                    SetTrackOn(t, false);
        } else if (shift) {
            const int n = cur - 0x10;
            song->setCurrentInstrument(n <= 0 ? 0 : n);
        } else if (cur > 0) {
            song->setCurrentInstrument(cur - 1);
        }
        return true;
    case 0x6E:   // keypad .
        song->setCurrentInstrument(cur < 0x2F ? cur + 0x10 : cur & 0xF);
        return true;
    case 0x6F:   // keypad /
        if (ctrl) {
            if (auto& f = ui::Tracker().soloTrack)
                f(a.edit.track);
            else
                for (int t = 0; t < med::MaxTracks; t++)
                    SetTrackOn(t, t == a.edit.track);
        } else {
            song->selectLastUsedInstrument();
        }
        return true;
    case 0x70:   // F1
        return shift ? ProgKey(0, ctrl) : true;
    case 0x71:   // F2: octave down
        if (shift)
            return ProgKey(1, ctrl);
        if (int o = med::Config::getValue(1700))
            med::Config::set(1700, o - 1, false);
        SetComboSel(med::Config::getValue(1700));
        return true;
    case 0x72:   // F3: octave up
        if (shift)
            return ProgKey(2, ctrl);
        if (int o = med::Config::getValue(1700); o < 9)
            med::Config::set(1700, o + 1, false);
        SetComboSel(med::Config::getValue(1700));
        return true;
    case 0x73:   // F4
        return shift ? ProgKey(3, ctrl) : true;
    case 0x74: case 0x75: case 0x76: case 0x77: {   // F5..F8: line 0, 1/4, 1/2, 3/4 of the block
        if (shift)
            return ProgKey(vk - 0x70, ctrl);
        {
            std::lock_guard<std::recursive_mutex> g(ss->position.lock);
            const med::Block* b = ss->getCurrentBlock();
            const int lines = b ? b->numLines : 0;
            med::PlayPosition p(ss->position);
            p.setLine((vk - 0x74) * lines / 4);
            ss->setPosition(p);
        }
        return PositionMoved();
    }
    case 0x78: case 0x79: case 0x7A: case 0x7B:   // F9..F12
        return shift ? ProgKey(vk - 0x70, ctrl) : false;
    case 0xBC:   // , (Shift: MIDI preset down)
    case 0xBE: { // . (Shift: MIDI preset up)
        if (!shift)
            return false;
        med::Instrument& ins = song->instruments[size_t(cur)];
        if (ins.type != med::InstrumentType::Midi)
            return true;
        const int p = vk == 0xBC ? ins.midiProgram - 1 : ins.midiProgram + 1;
        if (p >= 0 && p <= 0x80)
            ins.setMidiPreset(p);
        return true;
    }
    default:
        return false;
    }
}

// OctaMEDWin's WM_KEYDOWN (0x471D70: the commands above, then the note
// keys, which the tracker's own port handles before passing keys on).
// Alt + digit is MED's WM_MENUCHAR hotkey. The numeric keypad cannot be
// told from the main keys here; its *, /, + and - come as those
// characters and are taken as the keypad's.
bool KeyDown(const editor::Key& k)
{
    int vk = editor::keys::VirtualKey(k);
    if (k.alt && vk >= '0' && vk <= '9')
        return HandleWindowHotkey(vk);
    if (k.text == "*")
        vk = 0x6A;
    else if (k.text == "/")
        vk = 0x6F;
    else if (k.text == "+")
        vk = 0x6B;
    else if (k.text == "-")
        vk = 0x6D;
    if (!vk)
        return false;
    const bool used = HandleKey(vk, k.shift, k.control, k.alt);
    if (used)
        commands::RefreshStates();
    return used;
}

// 0x46F870: with chords on key release (cfg 1703) the chord ends.
bool KeyUp(const editor::Key&)
{
    if (!med::Config::getValue(1703))
        return false;
    if (auto& f = ui::Tracker().finishChordEntry)
        f();
    return true;
}

// 0x4B07E0: Alt+0..9 open MED's windows (1: the main window).
bool HandleWindowHotkey(int key)
{
    if (key < '0' || key > '9')
        return false;
    static constexpr int kIds[10] = {40080, 0, 40043, 40047, 40046, 40058, 40068, 40111, 40078, 40086};
    if (key == '1') {
        FocusMain();   // SetWindowPos(main, HWND_TOP)
        return true;
    }
    Command(kIds[key - '0']);
    return true;
}

// 0x4705B0
void OnMidiInput(uint32_t msg)
{
    med::Song* song = Song();
    if (!song)
        return;
    const bool chords = med::Config::getValue(1703) != 0;
    med::debugTrace("Midi = %8.8x\n", msg);
    const uint32_t status = msg & 0xF0;
    auto& tr = ui::Tracker();
    if (status == 0x80 || (msg & 0xFF00F0) == 0x90) {   // note off, or note on with velocity 0
        if (chords && tr.finishChordEntry)
            tr.finishChordEntry();
        return;
    }
    if (status != 0x90)
        return;
    int velocity = (msg >> 16) & 0x7F;
    if (!A().midiInUseVelocity)
        velocity = 127;
    const uint8_t key = uint8_t(msg >> 8);
    if (key >= 0x7F)
        return;
    const bool edit = med::Config::getValue(1701) != 0;
    const unsigned instr = med::findInstrumentForMidiChannel(uint8_t((msg & 0xF) + 1));
    med::Instrument* ins = song->instrument(instr);
    if (!ins)
        return;
    uint8_t note = uint8_t(key + 1);
    uint8_t entered = note;
    if (ins->type != med::InstrumentType::Midi && ins->type != med::InstrumentType::Vst &&
        ins->type != med::InstrumentType::HighLife) {
        int oct = med::Config::getValue(1700);
        if (note > 0x0C) {
            note = uint8_t(key - 11);
            entered = note;
        }
        if (oct) {
            do {
                --oct;
                if (note > 0x0C)
                    note = uint8_t(note - 12);
            } while (oct);
            entered = note;
        }
    }
    if (chords && tr.beginChordEntry)
        tr.beginChordEntry();
    if (edit && tr.forwardToCurrentTrack)
        tr.forwardToCurrentTrack(entered, 0, int(instr) + 1, velocity);
    if (ins->type != med::InstrumentType::Midi) {
        if (tr.previewNote)
            tr.previewNote(note, instr, A().edit.track);
        if (!edit && chords && tr.chordAdvanceTrack)
            tr.chordAdvanceTrack(false);
    }
}

// 0x4B3500: TrackerWin::forwardToCurrentTrack(a, b, 0, 127).
void SetCursorPos(int a, int b)
{
    if (auto& f = ui::Tracker().forwardToCurrentTrack)
        f(uint8_t(a), b, 0, 127);
}

// 0x46F380: TrackerWin::setCmdPage(cmdPage + 1).
void UpdateCmdPageDisplay()
{
    med::host().setCmdPage(A().edit.cmdPage + 1);
}

// 0x4B3E10
void OnContextMenu(float x, float y)
{
    ui::PopupMenu(generated::MenuId::Main, 4, x, y);
}

// 0x4B4210: WM_COMMAND 0x9C45 (File/Exit, which asks about changes).
void OnClose()
{
    med::debugTrace("OnClose!!\n");
    slint::invoke_from_event_loop([] { Command(40005); });
}

// wndProc WM_ACTIVATEAPP: while another program is active (and cfg 2211
// asks for it) the display does not follow the playing position; back
// here it is refreshed. AudioDevice::selectLatency (MED's DirectSound
// buffer size per activation) has no counterpart with SDL's device.
void OnActivateApp(bool active)
{
    if (active) {
        A().followFlag = false;
        SendMain(med::MainMsg::RefreshPosition);
    } else if (med::Config::getValue(2211)) {
        A().followFlag = true;
    }
}

// wndProc WM_DROPFILES: a .med file replaces the song (after the
// question); MED left the module's file name as it was.
void OnDropFile(const std::string& path)
{
    std::string ext = std::filesystem::path(path).extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    if (ext != ".med")
        return;
    OctaMEDApp::confirmDiscardChanges([path] { OctaMEDApp::setSong(OctaMEDApp::LoadSongFile(path)); });
}

void FocusMain()
{
    // TODO(integration): MED's main window passed the focus to the tracker
    // (onSetFocus 0x4B4270); the window's key scope takes it here.
    Ui().invoke_focus_main();
}

} // namespace mainwin::OctaMEDWin
