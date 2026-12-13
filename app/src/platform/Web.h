// The browser side of the web (Emscripten) build: what the page offers the
// program and what the page calls back. The page itself is app/web/
// (shell.html, med_pre.js, MedWeb.cmake); everything here is under
// __EMSCRIPTEN__ and compiles to nothing on the desktop.
//
// The build is single-threaded (no pthreads, so no COOP/COEP headers are
// needed) and has no ASYNCIFY: main returns into emscripten_set_main_loop,
// and nothing may block. libmed's few threads (MIDI sysex sending, sample
// recording) are not started on the web. Audio is SDL's Web Audio, pumped
// on the main thread. Web MIDI arrives through RtMidi on the main thread.
//
// Files (med_pre.js mounts and loads them before main):
//   /med                  persistent (IndexedDB) folder: MED.cfg
//   /med/Songs            modules opened from the page, dropped or saved
#pragma once

#ifdef __EMSCRIPTEN__

#include <functional>
#include <string>

namespace web {

// The persistent folder and its songs folder (no trailing slash).
const char* DataDir();   // "/med"
const char* SongsDir();  // "/med/Songs"

// What the page calls back. Each runs on the main thread from a browser
// event, outside the frame: hand UI work to the loop
// (slint::invoke_from_event_loop) rather than doing it there.
struct Hooks {
    // A module was picked (ShowOpenDialog, the page's Open button) or dropped
    // on the page; it has been copied into SongsDir() first.
    std::function<void(const std::string& path)> openFile;
    // The page's "Download song": the current song's file, "" if none.
    std::function<std::string()> songPath;
    // Web MIDI access was granted (first click/key) or a device came or went:
    // open the configured ports again, refresh the lists.
    std::function<void()> midiReady;
};

// Before SDL_Init: SDL hints (keyboard from the canvas only, so the page's
// buttons keep theirs) and the page told that the program runs.
void Init();
// Once the UI is wired up.
void SetHooks(Hooks hooks);

// The page's file picker (File > Open): the chosen module is copied into
// SongsDir() and handed to Hooks::openFile. false if the browser refused
// (no recent user gesture): the page says to use its Open button.
bool ShowOpenDialog();
// The browser's file picker for any file (`accept`: ".med,.mod"): the file
// is copied into DataDir()/Files and its path handed to `done` (on the main
// thread, from the browser event). false if the browser refused.
bool PickFile(const std::string& accept, std::function<void(const std::string& path)> done);
// Hands a file of the virtual file system to the browser as a download.
void Download(const std::string& path);
// Writes the persistent folder to IndexedDB (soon, asynchronously). Call it
// after writing anything under DataDir() (MED.cfg, saving a song).
void SyncFS();

// The song has unsaved changes: the page asks before it is closed or
// reloaded (beforeunload).
void SetModified(bool modified);
// The browser's confirm(): true for OK.
bool Confirm(const std::string& text);

// The page's status line, and its message bar (instead of a blocking alert).
void SetStatus(const std::string& text, bool error = false);
void Message(const std::string& text);

} // namespace web

#endif // __EMSCRIPTEN__
