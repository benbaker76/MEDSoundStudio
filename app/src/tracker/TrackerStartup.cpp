// The tracker's start-up: what MED's main window did with its TrackerWin
// (g_app+676) when messages came, as subscriptions; the ui::Tracker()
// hooks libmed's edit operations and the main window's port call; the
// commands of the tracker's context menu (MENU 181).
#include "App.h"
#include "Commands.h"
#include "editor/TrackerView.h"
#include "tracker/NoteEntry.h"
#include "ui/HostEvents.h"
#include "ui/Startup.h"

#include <med/AppState.h>
#include <med/EditOps.h>
#include <med/Player.h>
#include <med/Song.h>

namespace tracker {

namespace {

editor::TrackerView& T() { return TheApp().editors.Tracker(); }

} // namespace

MED_UI_STARTUP(55)
{
    // ---- the hooks -----------------------------------------------------------
    ui::TrackerHooks& h = ui::Tracker();
    h.clearSelection = [] { T().ClearSelection(); };
    h.invalidateCells = [](int t0, int l0, int t1, int l1) { T().InvalidateCells(t0, l0, t1, l1); };
    h.setCurrentTrack = [](int track) { T().SetCurrentTrack(track); };
    h.setCmdPage = [](int page) { T().SetCmdPage(page); };
    h.advanceAfterNoteEntry = [](int line, int track, uint8_t instr) { T().AdvanceAfterNoteEntry(line, track, instr); };
    h.forwardToCurrentTrack = [](uint8_t note, int key, int instr, int volume) {
        return T().ForwardToCurrentTrack(note, key, instr, volume);
    };
    h.beginChordEntry = [] { T().BeginChordEntry(); };
    h.chordAdvanceTrack = [](bool done) { return T().ChordAdvanceTrack(done); };
    h.finishChordEntry = [] { T().FinishChordEntry(); };
    h.previewNote = [](uint8_t note, unsigned instr, int track) { tracker::previewNote(note, instr, track); };
    h.setTrackOn = [](int track, bool on) { T().SetTrackOn(track, on); };
    h.setAllTracksOn = [](bool on) { T().SetAllTracksOn(on); };
    h.soloTrack = [](int track) { T().SoloTrack(track); };
    h.toggleSelectTrack = [] { T().ToggleSelectTrack(); };
    h.toggleSelectAll = [] { T().ToggleSelectAll(); };
    h.syncToSubSong = [](bool force) { T().SyncToSubSong(force); };
    h.reapplySettings = [] { T().ReapplySettings(); };
    h.refreshTrackHeader = [](int track) { T().RefreshTrackHeader(track); };

    // ---- OctaMEDWin::onUserMessage (0x4B7960): its TrackerWin cases --------
    // 0x8100: syncToSubSong(position lock, 0).
    ui::OnMainMsg(med::MainMsg::RefreshPosition, [](uintptr_t, intptr_t) {
        if (med::app().curSong)
            T().SyncToSubSong(false);
    });
    // 0x8101: syncToSubSong(.., 1); the current track kept inside the block.
    ui::OnMainMsg(med::MainMsg::SongChanged, [](uintptr_t, intptr_t) {
        med::Song* song = med::app().curSong.get();
        if (!song || !song->curSubSong)
            return;
        T().SyncToSubSong(true);
        if (med::Block* b = song->curSubSong->getCurrentBlock(); b && med::app().edit.track >= b->numTracks)
            T().SetCurrentTrack(b->numTracks - 1);
    });
    // 0x8107: Player::setTrackEnabled(wParam, lParam != 0). TODO(integration):
    // ui-main's port of onUserMessage may handle it as well (the same call).
    ui::OnMainMsg(med::MainMsg::TrackMute, [](uintptr_t w, intptr_t l) {
        if (med::Player* p = med::app().player.get(); p && w < 64)
            p->setTrackEnabled(int(w), l != 0);
        T().RefreshTrackHeader(int(w));
    });
    // 0x810D: refreshTrackHeader(wParam) (track name / mix group).
    ui::OnMainMsg(med::MainMsg::TrackHeader, [](uintptr_t w, intptr_t) { T().RefreshTrackHeader(int(w)); });
    // 0x8111: reapplySettings (Display Settings, the tracker font).
    ui::OnMainMsg(med::MainMsg::TrackerDisplay, [](uintptr_t, intptr_t) { T().ReapplySettings(); });

    // ---- the name edit -------------------------------------------------------
    const TrackerUi& u = (*TheApp().ui)->global<TrackerUi>();
    u.on_name_edit_done([](bool commit, slint::SharedString text) {
        NameEditDone(commit, std::string(text.data(), text.size()));
    });

    // ---- MENU 181's commands -------------------------------------------------
    // Cut / Copy / Paste (0x9CA0..0x9CA2) were OctaMEDWin's (0x44B760) cases,
    // calling the range buffer of EditClipboard (g_app+2564); the main
    // window's port registers them, unless it has not: then here.
    struct Cmd {
        int id;
        void (*run)();
    };
    static const Cmd kCmds[] = {
        {40096, [] { if (auto& e = med::app().editOps) e->cutRange(); }},
        {40097, [] { if (auto& e = med::app().editOps) e->copyRange(); }},
        {40098, [] { if (auto& e = med::app().editOps) e->pasteRangeBuffer(); }},
    };
    for (const Cmd& c : kCmds)
        if (!commands::Registered(c.id))
            commands::Register(c.id, {c.run});
}

} // namespace tracker
