// The commands that open the song / sequence / edit dialogs (MED's cmd_*
// handlers 0x448160..0x449B30, cases of OctaMEDWin's WM_COMMAND switch
// 0x44B760; 0x9D46 was TrackerWin's), and the dialogs' share of the host
// notifications (DialogManager::refreshControl from libmed, the main
// window's position / song refreshes).
#include "Commands.h"
#include "dialogs/song/AnnoDlg.h"
#include "dialogs/song/BlockListDlg.h"
#include "dialogs/song/BlockPropertiesDlg.h"
#include "dialogs/song/ExpandShrinkDlg.h"
#include "dialogs/song/FindReplaceDlg.h"
#include "dialogs/song/GenSlideDlg.h"
#include "dialogs/song/InsertCmdDlg.h"
#include "dialogs/song/MixGroupDlg.h"
#include "dialogs/song/PlaySeqDlg.h"
#include "dialogs/song/RecSampleDlg.h"
#include "dialogs/song/SectionSeqDlg.h"
#include "dialogs/song/SongHelpers.h"
#include "dialogs/song/SongListDlg.h"
#include "dialogs/song/SongPropertiesDlg.h"
#include "dialogs/song/TempoDlg.h"
#include "dialogs/song/TransposeDlg.h"
#include "dialogs/song/VolEchoDlg.h"
#include "ui/HostEvents.h"
#include "ui/Startup.h"

namespace song {

namespace {

template <typename T>
void Open()
{
    ui::Dialog::Show(std::make_unique<T>());
}

// What the main window's display update last saw (g_dispNumBlocks,
// g_dispLastBlock, g_dispLastPlaySeq, g_dispNumPlaySeqs, g_dispPlaySeqLength,
// g_dispLastPlaySeqPos, g_dispNumSections, g_dispLastSectionPos).
struct Seen {
    const void* subSong = nullptr;
    size_t blocks = 0, playSeqs = 0, playSeqLen = 0, sections = 0, subSongs = 0;
    int block = -1, playSeq = -1, playSeqPos = -1, sectionPos = -1, curSubSong = -1;
} g_seen;

} // namespace

void RefreshSeqDialogs(bool force)
{
    med::Song* s = CurSong();
    med::SubSong* ss = CurSubSong();
    if (!s || !ss) {
        g_seen = {};
        return;
    }
    int block, playSeq, playSeqPos, sectionPos;
    {
        std::lock_guard<std::recursive_mutex> g(ss->position.lock);
        block = ss->position.block;
        playSeq = ss->position.playSeq;
        playSeqPos = ss->position.playSeqPos;
        sectionPos = ss->position.sectionPos;
    }
    med::PlaySeq* ps = CurPlaySeq();
    const size_t psLen = ps ? ps->entries.size() : 0;
    if (force || g_seen.subSong != ss) {
        // refreshControls(dword_D4FCFC): every list and its controls
        for (int id : {1119, 1082, 1088, 1083, 1106, 1333})
            CtrlDescDialog::RefreshEverywhere(id);
    } else {
        if (g_seen.blocks == ss->blocks.size()) {
            if (g_seen.block != block)
                BlockListDlg::Refresh();
        } else {
            CtrlDescDialog::RefreshEverywhere(1119);
        }
        if (g_seen.playSeq == playSeq && g_seen.playSeqs == ss->playSeqs.size()) {
            if (g_seen.playSeqLen == psLen && g_seen.blocks == ss->blocks.size()) {
                if (g_seen.playSeqPos != playSeqPos)
                    PlaySeqDlg::Refresh();
            } else {
                CtrlDescDialog::RefreshEverywhere(1082);
            }
        } else {
            CtrlDescDialog::RefreshEverywhere(1082);
            CtrlDescDialog::RefreshEverywhere(1088);
            CtrlDescDialog::RefreshEverywhere(1083);
        }
        if (g_seen.sections == ss->sections.size() && g_seen.playSeqs == ss->playSeqs.size()) {
            if (g_seen.sectionPos != sectionPos)
                SectionSeqDlg::Refresh();
        } else {
            CtrlDescDialog::RefreshEverywhere(1106);
        }
        if (g_seen.subSongs != s->subSongs.size() || g_seen.curSubSong != s->curSubSongIndex)
            CtrlDescDialog::RefreshEverywhere(1333);
    }
    g_seen.subSong = ss;
    g_seen.blocks = ss->blocks.size();
    g_seen.block = block;
    g_seen.playSeq = playSeq;
    g_seen.playSeqs = ss->playSeqs.size();
    g_seen.playSeqLen = psLen;
    g_seen.playSeqPos = playSeqPos;
    g_seen.sections = ss->sections.size();
    g_seen.sectionPos = sectionPos;
    g_seen.subSongs = s->subSongs.size();
    g_seen.curSubSong = s->curSubSongIndex;
}

MED_UI_STARTUP(60)
{
    // 0x448D10 cmd_songProperties ... 0x449B30 cmd_recordSample
    commands::Register(40050, {Open<SongPropertiesDlg>});   // 0x9C72 cmd_songProperties 0x448D10
    commands::Register(40051, {Open<AnnoDlg>});             // 0x9C73 cmd_annotation 0x448630
    commands::Register(40056, {Open<TransposeDlg>});        // 0x9C78 cmd_transpose 0x449040
    commands::Register(40057, {Open<GenSlideDlg>});         // 0x9C79 cmd_genSlide 0x4490D0
    commands::Register(40078, {Open<PlaySeqDlg>});          // 0x9C8E cmd_playSeq 0x448B10
    commands::Register(40109, {Open<PlaySeqDlg>});          // 0x9CAD
    commands::Register(40079, {Open<FindReplaceDlg>});      // 0x9C8F cmd_findReplace 0x448160
    commands::Register(40081, {Open<SongListDlg>});         // 0x9C91 cmd_songList 0x448730
    commands::Register(40087, {Open<VolEchoDlg>});          // 0x9C97 cmd_volEcho 0x449190
    // Song > Block List / Block Properties (menu) and their toolbar buttons
    // (ui-main also aliases the toolbar ids to the menu ids: both open them)
    commands::Register(40077, {Open<BlockListDlg>});        // 0x9C8D cmd_blockList 0x4488B0
    commands::Register(40107, {Open<BlockListDlg>});        // 0x9CAB (toolbar)
    commands::Register(40086, {Open<BlockPropertiesDlg>});  // 0x9C96 cmd_blockProperties 0x448830
    commands::Register(40108, {Open<BlockPropertiesDlg>});  // 0x9CAC (toolbar)
    commands::Register(40111, {Open<SectionSeqDlg>});       // 0x9CAF cmd_sectionSeq 0x448A90
    commands::Register(40185, {Open<TempoDlg>});            // 0x9CF9 cmd_tempo 0x448C10
    commands::Register(40202, {[] {                         // 0x9D0A cmd_recordSample 0x449B30: only with a song
                                   if (CurSong())
                                       Open<RecSampleDlg>();
                               },
                               [] { return CurSong() != nullptr; }});
    commands::Register(40204, {Open<MixGroupDlg>});         // 0x9D0C cmd_dialog146 0x448C90
    commands::Register(40259, {Open<ExpandShrinkDlg>});     // 0x9D43 cmd_expandShrink 0x449230
    commands::Register(40262, {Open<InsertCmdDlg>});        // 0x9D46 (TrackerWin's WM_COMMAND)

    // libmed's refreshControl / reinitControl (DialogManager 0x451E00 / 0x451E80)
    ui::OnRefreshControl([](int id, bool reinit) {
        CtrlDescDialog::RefreshEverywhere(id, reinit);
        // MixGroupDlg::fillGroupList's refreshControl(1286) after a group change
        if (id == 1286)
            CtrlDescDialog::RefreshEverywhere(1291);
    });
    ui::OnMainMsg(med::MainMsg::RefreshPosition, [](uintptr_t, intptr_t) { RefreshSeqDialogs(false); });
    for (med::MainMsg m : {med::MainMsg::SongChanged, med::MainMsg::TitleChanged, med::MainMsg::StatusRefresh,
                           med::MainMsg::LoadSong})
        ui::OnMainMsg(m, [](uintptr_t, intptr_t) {
            RefreshSeqDialogs(true);
            CtrlDescDialog::RefreshAllOpen();
        });
    CtrlDescDialog::SetAfterChangeHook([] { RefreshSeqDialogs(false); });
}

} // namespace song
