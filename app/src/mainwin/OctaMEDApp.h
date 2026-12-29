// OctaMEDApp (g_app, 0xDC8BC0): the UI half of MED's application object
// and the app module's commands. libmed holds the engine half
// (med::app(), AppState.h); this is what OctaMEDApp's methods did with it
// and with the windows: the song in use, the confirm-discard question, the
// MIDI switches, and the File / Insert / Delete / Play / Help commands
// (the cmd_* functions 0x448010..0x44B660 that are ui-main's).
//
// MED asked its questions modally (MessageBox, GetOpenFileName returned
// the answer); here the answer comes to a callback, so what MED did after
// the question is in the continuation.
#pragma once

#include <functional>
#include <memory>
#include <string>

namespace med {
class Song;
}

namespace mainwin::OctaMEDApp {

// ---- construction / destruction (0x4B9DE0 / 0x4B8920) ----------------------
// The engine objects OctaMEDApp's constructor made (registry key and its
// settings, language, version strings, edit clipboard, patch names,
// instrument pool, programmable keys). Before the window.
void Construct();
// MidiOut / MidiIn (they enumerate the devices, so after the MIDI backend
// was installed by the start-up hooks) and the main window's MIDI sink.
void ConstructMidi();
// 0x4B8920: what the destructor released, and the settings file saved.
void Destroy();

// ---- methods --------------------------------------------------------------
// 0x4B37A0: asks (string 394, OK / Cancel) when the song was modified;
// `then` runs when MED returned true (not modified, or OK).
void confirmDiscardChanges(std::function<void()> then);
// 0x4B5010: stops the player, replaces the song (null: none), menu states,
// sub-song 0, play time cleared.
void setSong(std::unique_ptr<med::Song> song);
// 0x4B38B0 (symbols: setFollowFlag)
void setFollowFlag(bool on);
// 0x4B3900: the instrument list's 0x8101.
void notifyWindow6001(intptr_t lParam);
// 0x4B3920: MIDI input on / off (menu 40252).
void setOption23020(bool on);
// The port's: "Follow MIDI Clock In" needs the MIDI input open (MED opens it
// only by MIDI > Input Active, which it doesn't keep). `quiet`: no message
// when there is no input device (at start-up).
void openInputForClock(bool quiet);
// 0x4B3970: MIDI input velocity (menu 40299).
void setOption23796(bool on);
// 0x4B50C0: MIDI output on / off (menu 40251).
void setOption2612(bool on);
// 0x491C70 getCurrentSong, 0x4BF310 app_getCurSong
med::Song* getCurrentSong();
// 0x433BB0: DialogManager::refreshControls(dword_D4FB3C).
void updateCmdGroup();
// 0x434E40 app_notifySongModified
void notifySongModified();

// ---- file -------------------------------------------------------------------
// MED's song loader with its errors reported (null on failure).
std::unique_ptr<med::Song> LoadSongFile(const std::string& path);
// 0x4477B0: <exe dir>default.med if it exists, else "".
std::string findDefaultSongPath();
// The File menu's recent files changed (mru_updateMenu 0x4B8C60's menu half).
void UpdateMruMenu(const std::string& newPath);

} // namespace mainwin::OctaMEDApp

namespace mainwin {

// The app module's commands, by MED's names.
void app_newSong();                 // 0x447D80
void app_openSongDialog();          // 0x447ED0
void app_saveSong(int arg);         // 0x447B10
void app_saveAsDialog(std::function<void()> saved);   // 0x449CB0 (true -> `saved`)
std::string app_getHelpFilePath();  // 0x44A040
void cmd_quit();                    // 0x448010
void cmd_splitBlock();              // 0x4481E0
void cmd_joinBlocks();              // 0x4481F0
void cmd_loadInstrument();          // 0x448200
void cmd_insertTrack();             // 0x448260
void cmd_insertTrackAllBlocks();    // 0x448280
void cmd_insertLine();              // 0x4482A0
void cmd_insertPlaySeqEntry();      // 0x4482B0
void cmd_deleteBlock();             // 0x448360
void cmd_deleteInstrument();        // 0x4483B0
void cmd_removeUnusedInstruments(); // 0x4483E0
void cmd_deleteTrack();             // 0x448400
void cmd_deleteTrackAllBlocks();    // 0x448420
void cmd_deleteLine();              // 0x448440
void cmd_toggleMidiOption20540();   // 0x448D90
void cmd_toggleOption23796();       // 0x448DB0
void cmd_toggleOption23036();       // 0x448DD0
void cmd_midiReset1();              // 0x449000
void cmd_midiReset2();              // 0x449020
void cmd_rotateRange();             // 0x4490C0
void cmd_op44E640_0();              // 0x449150
void cmd_op44E640_1();              // 0x449170
void cmd_compactInstruments();      // 0x449210
void cmd_setOption1507On();         // 0x449480
void cmd_setOption1507Off();        // 0x4494A0
void cmd_playSong();                // 0x4497E0
void cmd_playSongContinue();        // 0x449800
void cmd_playBlock();               // 0x449840
void cmd_playBlockToggle();         // 0x449860
void cmd_stop();                    // 0x4498A0
// The port's: MIDI clock in (med::MidiSync), MainMsg::MidiTransport.
void midiTransport(int kind, intptr_t songPosition);
void cmd_toolbarOption1701();       // 0x4498B0
void cmd_toolbarOption1702();       // 0x4498E0
void cmd_toolbarOption1703();       // 0x449910
void cmd_toolbarCombo1700(int sel); // 0x449940
void cmd_mergeSongFile();           // 0x449A20
void cmd_saveSong();                // 0x449D10
void cmd_saveSongAs();              // 0x449D70
void cmd_deleteLastBlock();         // 0x449DB0
void cmd_openRecentFile(int slot);  // 0x449E20 (the ten thunks 0x449FA0..0x44A030: slot 0..9)
// Opens a song file as the recent files do (remember: add it to them).
void openSongPath(const std::string& path, bool remember);
#ifdef __EMSCRIPTEN__
// The page's "Download song": the song's file, saved first if it was changed.
void downloadSong();
#endif
void cmd_openHelpFile(const char* file);   // the cmd_help* functions 0x44A3C0..0x44B2A0
void cmd_helpContents();            // 0x44B480
void cmd_instrumentComboSelect(int sel);   // 0x44B4D0
void cmd_insertNewBlock();          // 0x44B550
void cmd_appendNewBlock();          // 0x44B660

} // namespace mainwin
