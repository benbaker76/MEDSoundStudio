// OctaMEDWin::onCommand (0x44B760): the main window's WM_COMMAND switch, as
// command handlers. The cases that called another part's cmd_* function
// (the dialogs, the editors' windows) are registered by those parts' ports;
// the toolbar's duplicates of them (0x9CA4 .. 0x9CAF) forward to the menu's
// id here. 0x449990 OctaMEDWin::onMenuCommand only logged "Help menu
// selected" for WM_INITMENUPOPUP of menu 8.
#include "Commands.h"

#include <SDL3/SDL.h>

#include "App.h"
#include "FileDialogs.h"
#include "LangStrings.h"
#include "dialogs/MessageBox.h"
#include "mainwin/OctaMEDApp.h"
#include "mainwin/OctaMEDWin.h"
#include "ui/Startup.h"

#include <med/AppRegistry.h>
#include <med/AppState.h>
#include <med/Config.h>
#include <med/EditOps.h>
#include <med/Errors.h>
#include <med/FXEngine.h>
#include <med/MidiIn.h>
#include <med/MidiOut.h>
#include <med/Player.h>
#include <med/Song.h>

namespace mainwin {

namespace {

med::AppState& A() { return med::app(); }
bool HaveSong() { return A().curSong != nullptr; }

void Ops(void (med::EditOps::*fn)())
{
    if (A().editOps)
        (A().editOps.get()->*fn)();
}

// The settings files (cmd_loadConfig 0x449790 / cmd_saveConfigAs 0x449740:
// FileReq g_configFile, strings 216 / 217, *.cfg; cmd_saveDefaultConfig 0x44B3B0).
std::string g_configDir;

void LoadConfig()
{
    files::Open({{med::loadStr(678), "cfg"}, {med::loadStr(666), "*"}}, g_configDir, 1,
                [](const std::string& path, int) {
                    g_configDir = std::filesystem::path(path).parent_path().string();
                    try {
                        med::Config::loadFile(path);
                        OctaMEDApp::openInputForClock(true);
                    } catch (const med::OM_Error& e) {
                        ui::MessageBox(e.message(), med::loadStr(e.captionId()), ui::MB_OK | ui::MB_ICONEXCLAMATION);
                    }
                    commands::RefreshStates();
                });
}

void SaveConfigAs()
{
    files::Save({{med::loadStr(678), "cfg"}}, g_configDir.empty() ? std::string("MED.cfg") : g_configDir + "/MED.cfg", 1,
                [](const std::string& path, int) {
                    g_configDir = std::filesystem::path(path).parent_path().string();
                    try {
                        med::Config::saveFile(path);
                    } catch (const med::OM_Error& e) {
                        ui::MessageBox(e.message(), med::loadStr(e.captionId()), ui::MB_OK | ui::MB_ICONEXCLAMATION);
                    }
                });
}

// A toolbar button that was a second case label of a menu command.
void Alias(int id, int target)
{
    commands::Register(id, {[target] { commands::Run(target); }, [target] { return commands::Enabled(target); },
                            [target] { return commands::Checked(target); }});
}

void Help(int id, const char* file)
{
    commands::Register(id, {[file] { cmd_openHelpFile(file); }});
}

} // namespace

MED_UI_STARTUP(60)
{
    using commands::Register;
    auto song = [] { return HaveSong(); };
    auto playing = [](intptr_t mode) {
        med::Player* p = A().player.get();
        return p && p->playing && (mode == 1 ? p->playPos.blockOnly != 0 : p->playPos.blockOnly == 0);
    };

    // File
    Register(40033, {app_newSong});                               // 0x9C61
    Register(40031, {app_openSongDialog});                        // 0x9C5F
    Register(40238, {cmd_mergeSongFile});                         // 0x9D2E
    Register(40032, {cmd_saveSong, song});                        // 0x9C60
    Register(40004, {cmd_saveSongAs, song});                      // 0x9C44 (40004)
    Register(40005, {cmd_quit});                                  // 0x9C45
    // 28672..28681: the recent files (cmd_openRecentFile1..10 0x449FA0, 0x449FB0, 0x449FC0, 0x449FD0,
    // 0x449FE0, 0x449FF0, 0x44A000, 0x44A010, 0x44A020, 0x44A030: slot 0..9)
    for (int i = 0; i < 10; i++)
        Register(28672 + i, {[i] { cmd_openRecentFile(i); }});

    // Edit (EditClipboard at g_app+2564)
    Register(40096, {[] { Ops(&med::EditOps::cutRange); }});      // 0x9CA0
    Register(40097, {[] { Ops(&med::EditOps::copyRange); }});     // 0x9CA1
    Register(40098, {[] { Ops(&med::EditOps::pasteRangeBuffer); }});   // 0x9CA2 (loc_4456C0)
    Register(40036, {[] { Ops(&med::EditOps::rangeOperation); }});     // 0x9C64
    Register(40037, {[] { Ops(&med::EditOps::cutTrack); }});      // 0x9C65
    Register(40038, {[] { Ops(&med::EditOps::copyTrack); }});     // 0x9C66
    Register(40039, {[] { Ops(&med::EditOps::pasteTrack); }});    // 0x9C67
    Register(40040, {[] { Ops(&med::EditOps::cutBlock); }});      // 0x9C68
    Register(40041, {[] { Ops(&med::EditOps::copyBlock); }});     // 0x9C69
    Register(40042, {[] { Ops(&med::EditOps::pasteBlock); }});    // 0x9C6A
    Register(40240, {[] { med::Config::toggle(2450); }, nullptr,  // 0x9D30 Affect All Command Pages
                     [] { return med::Config::getValue(2450) != 0; }});
    Register(40082, {cmd_splitBlock});                            // 0x9C92
    Register(40083, {cmd_joinBlocks});                            // 0x9C93

    // Insert / Delete
    Register(40059, {cmd_insertNewBlock});                        // 0x9C7B
    Register(40084, {cmd_appendNewBlock});                        // 0x9C94
    Register(40068, {cmd_loadInstrument});                        // 0x9C84
    Register(40104, {cmd_loadInstrument});                        // 0x9CA8 (toolbar)
    Register(40061, {cmd_insertTrack});                           // 0x9C7D
    Register(40062, {cmd_insertTrackAllBlocks});                  // 0x9C7E
    Register(40070, {cmd_insertLine});                            // 0x9C86
    Register(40063, {cmd_insertPlaySeqEntry});                    // 0x9C7F
    Register(40064, {cmd_deleteBlock});                           // 0x9C80
    Register(40249, {cmd_deleteLastBlock});                       // 0x9D39
    Register(40071, {cmd_deleteInstrument});                      // 0x9C87
    Register(40073, {cmd_removeUnusedInstruments});               // 0x9C89
    Register(40065, {cmd_deleteTrack});                           // 0x9C81
    Register(40066, {cmd_deleteTrackAllBlocks});                  // 0x9C82
    Register(40072, {cmd_deleteLine});                            // 0x9C88
    Register(40239, {cmd_compactInstruments});                    // 0x9D2F

    // Play (toolbar check buttons follow 0x8110)
    Register(40089, {cmd_playSong});                              // 0x9C99
    Register(40028, {cmd_playSongContinue, nullptr, [playing] { return playing(2); }});   // 0x9C5C
    Register(40030, {cmd_playBlock});                             // 0x9C5E
    Register(40091, {cmd_playBlockToggle, nullptr, [playing] { return playing(1); }});    // 0x9C9B
    Register(40029, {cmd_stop});                                  // 0x9C5D
    Register(40092, {cmd_setOption1507On, nullptr, [] { return med::Config::getValue(1507) != 0; }});   // 0x9C9C
    Register(40093, {cmd_setOption1507Off, nullptr, [] { return med::Config::getValue(1507) == 0; }});  // 0x9C9D

    // MIDI
    Register(40251, {cmd_toggleMidiOption20540, nullptr,          // 0x9D3B MIDI Active
                     [] { return A().midiOut && A().midiOut->isEnabled(); }});
    Register(40252, {cmd_toggleOption23036, nullptr,              // 0x9D3C Input Active
                     [] { return A().midiIn && A().midiIn->isOpen(); }});
    Register(40299, {cmd_toggleOption23796, nullptr, [] { return A().midiInUseVelocity; }});   // 0x9D6B
    Register(40256, {[] { if (A().player) A().player->resetMidiState(); }});                  // 0x9D40
    Register(40257, {cmd_midiReset1});                            // 0x9D41 GM System On
    Register(40258, {cmd_midiReset2});                            // 0x9D42 GM System Off

    // Tools
    Register(40242, {cmd_op44E640_0});                            // 0x9D32 Using Command 03
    Register(40243, {cmd_op44E640_1});                            // 0x9D33 Using Commands 01/02
    Register(40088, {cmd_rotateRange});                           // 0x9C98 Spread Selection

    // Settings
    Register(40245, {LoadConfig});                                // 0x9D35
    Register(40246, {[] { med::Config::saveDefault(); }});        // 0x9D36 cmd_saveDefaultConfig
    Register(40247, {SaveConfigAs});                              // 0x9D37
    Register(40309, {[] { med::cmd_fxEngineCommand(); }});        // 0x9D75 VST System
    Register(40274, {[] { med::cmd_setLanguageGerman(); }});      // 0x9D52
    Register(40275, {[] { med::cmd_setLanguageFrench(); }});      // 0x9D53
    Register(40276, {[] { med::cmd_setLanguageEnglish(); }});     // 0x9D54

    // Toolbar: edit mode, spacing, chords (cfg 1701..1703)
    Register(40099, {cmd_toolbarOption1701, nullptr, [] { return med::Config::getValue(1701) != 0; }});   // 0x9CA3
    Register(40102, {cmd_toolbarOption1702, nullptr, [] { return med::Config::getValue(1702) != 0; }});   // 0x9CA6
    Register(40103, {cmd_toolbarOption1703, nullptr, [] { return med::Config::getValue(1703) != 0; }});   // 0x9CA7
    Alias(40100, 40043);   // 0x9CA4 Sample Editor
    Alias(40101, 40047);   // 0x9CA5 SynthSound Editor
    Alias(40105, 40080);   // 0x9CA9 Instrument Properties
    Alias(40106, 40058);   // 0x9CAA Instrument Pool
    Alias(40107, 40077);   // 0x9CAB Block List
    Alias(40108, 40086);   // 0x9CAC Block Properties
    Alias(40109, 40078);   // 0x9CAD Playing Sequence
    Alias(40110, 40111);   // 0x9CAE Section Sequence

    // Help (exe dir\htm\...)
    Register(40052, {cmd_helpContents});                          // 0x9C74
    Help(40311, "HighLifeins.chm");    // 0x9D77 cmd_helpHighLifeInstruments 0x44A3C0
    Help(40312, "HighLifeHelp.chm");   // 0x9D78 cmd_helpHighLife 0x44A4D0
    Help(40313, "VSTiHost.chm");       // 0x9D79 cmd_helpVstiHost 0x44A5E0
    Help(40314, "vstefx.chm");         // 0x9D7A cmd_helpVstEffects 0x44A6F0
    Help(40284, "faq.chm");            // 0x9D5C cmd_helpFaq 0x44A800
    Help(40298, "credits.chm");        // 0x9D6A cmd_helpCredits 0x44A910
    Help(40300, "register.htm");       // 0x9D6C cmd_helpRegister 0x44B080
    Help(40301, "about_keys.chm");     // 0x9D6D cmd_helpAboutKeys 0x44AB30
    Help(40302, "shortcuts.htm");      // 0x9D6E cmd_helpShortcuts2 (cmd_helpShortcuts 0x44AA20: the same file) 0x44AF70
    Help(40303, "mailer.chm");         // 0x9D6F cmd_helpMailer 0x44AC40
    Help(40304, "win.chm");            // 0x9D70 cmd_helpWindows 0x44B190
    Help(40305, "dsk.htm");            // 0x9D71 cmd_helpDsk 0x44AE60
    Help(40306, "youtube.htm");        // 0x9D72 cmd_helpYoutube 0x44AD50
    Help(40307, "asio.htm");           // 0x9D73 cmd_helpAsio 0x44B2A0
    // Help > Visit the MED GitHub page (port addition; MED's forum item)
    commands::Register(41020, {[] { SDL_OpenURL("https://github.com/benbaker76/MEDSoundStudio"); }});
}

} // namespace mainwin
