// g_app's engine half (med/AppState.h). Every type AppState holds in a
// unique_ptr is complete here, so the destructor can be generated.
#include "med/AppState.h"

#include "med/EditOps.h"
#include "med/InstrPool.h"
#include "med/MEDRegistryKey.h"
#include "med/MidiIn.h"
#include "med/MidiOut.h"
#include "med/PatchNames.h"
#include "med/Player.h"
#include "med/ProgKeys.h"
#include "med/Song.h"

namespace med {

// The engine objects (song, player, MIDI, pools) are created by the program
// as OctaMEDApp's constructor did; the state starts empty. The constructing
// thread is taken as the UI thread (MED: GetCurrentThreadId in the ctor).
AppState::AppState()
    : mainThreadId(std::this_thread::get_id())
{
}

// Members go in reverse order: the player before the song it plays.
AppState::~AppState() = default;

// g_app (dword_DC8BC0). Never destroyed, as g_app lived until the process
// ended: destroying it at exit would run the Player's and the song's
// destructors after the statics they use (Config's tables, the settings
// store) are gone. Programs end the engine themselves first (shutdown()).
AppState& app()
{
    static AppState* s = new AppState;
    return *s;
}

void shutdown()
{
    AppState& a = app();
    if (a.player)
        a.player->stop();
    a.player.reset();
    std::lock_guard<std::recursive_mutex> g(a.songLock);
    a.curSong.reset();
}

} // namespace med
