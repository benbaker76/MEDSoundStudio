// The engine's half of MED's global application object, g_app
// (OctaMEDApp at dword_DC8BC0, >= 24008 bytes). Its UI half (main window,
// DialogManager +552, window list +588, OctaMEDWin +616 with its
// TrackerWin +676, fonts, help maps) belongs to the program (app/src), not
// libmed.
//
// A decompiled `*(_DWORD *)(g_app + 1572)` reads `med::app().curSong`; an
// offset not listed here is UI state (see analysis/merged/structs_merged.json
// "OctaMEDApp").
#pragma once

#include "med/Sample.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

namespace med {

class Song;
class Player;       // core.player      med/Player.h
class EditOps;      // core.ops         med/EditOps.h      (64-byte object, ctor 0x442DE0)
class PatchNames;   // midi             med/PatchNames.h
class MidiOut;      // midi             med/MidiOut.h
class MidiIn;       // midi             med/MidiIn.h
class InstrPool;    // io.config        med/InstrPool.h
class ProgKeys;     // core.song        med/ProgKeys.h
class MEDRegistryKey;  // io.config     med/MEDRegistryKey.h

// The tracker's edit cursor and selection as the edit operations read them
// (they lived in OctaMEDWin, embedded in g_app at +616, and its TrackerWin
// at +676: TrackerWin+684.. is g_app+1360..). The tracker view (app) keeps
// them current; TrackerWin::getSelection (0x4AA510) clamped them to the block.
struct EditCursor {
    int32_t track = 0;          // +1252 (OctaMEDWin+636)
    bool rangeMarked = false;   // +1360 (TrackerWin+684 hasSelection)
    int32_t rangeTrack0 = 0;    // +1364 (+688)
    int32_t rangeTrack1 = 0;    // +1368 (+692)
    int32_t anchorTrack = 0;    // +1372 (+696)
    int32_t rangeLine0 = 0;     // +1376 (+700)
    int32_t rangeLine1 = 0;     // +1380 (+704)
    int32_t anchorLine = 0;     // +1384 (+708)
    int32_t rangeMode = 0;      // +1388 (+712) 1 notes, 2 commands, 3 both
    int32_t cmdPage = 0;        // +1468 (OctaMEDWin+852)
};

struct AppState {
    AppState();
    ~AppState();   // out of line: the unique_ptrs' types are incomplete here
    AppState(const AppState&) = delete;
    AppState& operator=(const AppState&) = delete;

    std::string curDir;                          // +0   char[260]
    std::unique_ptr<MEDRegistryKey> regKey;      // +264 the app's registry key (AppRegistry.h's appRegistryKey())
    std::string appName = "MED SoundStudio";     // +268
    std::string companyName = "RBF Software";    // +368
    std::string versionStr;                      // +1604 "%d.%d (%s)"
    std::string versionShort;                    // +1634 "%d.%d"

    std::unique_ptr<Song> curSong;               // +1572 OctaMEDApp::setSong (0x4B5010)
    // +1576: the song lock. Edit operations and the mixer's whole render
    // (Mixer::fillBuffer) take it.
    std::recursive_mutex songLock;
    std::unique_ptr<Player> player;              // +1600

    EditCursor edit;                             // +1252..+1468
    std::unique_ptr<EditOps> editOps;            // +2564
    std::unique_ptr<PatchNames> patchNames;      // +2568 (embedded)
    std::unique_ptr<MidiOut> midiOut;            // +2612 (embedded)
    std::unique_ptr<MidiIn> midiIn;              // +23020 (embedded)
    bool midiInUseVelocity = false;              // +23796 (menu 0x9D6B)
    std::thread::id mainThreadId;                // +23808 the UI thread
    std::unique_ptr<InstrPool> instrPool;        // +23812 (embedded)
    std::unique_ptr<ProgKeys> progKeys;          // +23836 (embedded)
    bool modified = false;                       // +23996 set by every edit
    bool followFlag = false;                     // +23997 (cfg 2211)
    // +24000: EventScheduler::process sends MainMsg::RefreshPosition only
    // while this is 0 and increments it; the main window's handler resets it.
    std::atomic<int> refreshPending{0};

    // The sample editor's clipboards (globals in MED.exe).
    Sample sampleClipboard;                      // g_sampleClipboard  0xDC87B8
    Sample sampleCopyBuffer;                     // g_sampleCopyBuffer 0xDC87C4

    bool onMainThread() const { return std::this_thread::get_id() == mainThreadId; }
};

// g_app.
AppState& app();
// Stops the player and releases the player and the song: a program calls it
// before it ends (app() itself is never destroyed).
void shutdown();

} // namespace med
