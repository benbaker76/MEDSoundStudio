// PlayerSuspender (0x4885A0 / 0x489A00): shuts the mixer down around
// structural edits of the playing song and restarts it afterwards.
#include "med/PlayerSuspender.h"

#include "med/AppState.h"
#include "med/Config.h"
#include "med/MixGroup.h"
#include "med/Player.h"

namespace med {

// 0x4885A0
// Only the outermost guard acts, and only while the player holds the
// player lock (realtime playback; offline renders are left alone).
PlayerSuspender::PlayerSuspender()
{
    Player* p = app().player.get();
    if (!p)
        return;
    if (p->suspendNesting++)
        return;
    if (p->mutexHeld) {
        p->shutdown();
        if (Song* song = p->playingSong) {
            if (song->curSubSong->mixGroups)
                song->curSubSong->mixGroups->releaseBuffers();
        }
        suspended_ = true;
    }
}

// 0x489A00
// Re-initialises the mixer from the sub-song as it is now (tracks, stereo,
// master volume, tempo may have changed), or stops if the song is gone.
PlayerSuspender::~PlayerSuspender()
{
    Player* p = app().player.get();
    if (!p)
        return;
    --p->suspendNesting;
    if (!suspended_ || !p->mutexHeld)
        return;
    Song* song = p->playingSong;
    if (!song) {
        p->stop();
        return;
    }
    SubSong* ss = song->curSubSong;
    switch (Config::getValue(1504)) {
    case 0: p->mixRateHz = 11025; break;
    case 1: p->mixRateHz = 22050; break;
    case 2: p->mixRateHz = 44100; break;
    case 3: p->mixRateHz = 48000; break;
    default: break;
    }
    p->bufferSize = Config::getValue(1501);
    p->setOutputBuffer(ss->mixGroups.get());
    p->numTracks = ss->numTracks;
    p->init(p->mixRateHz, p->numTracks, (ss->flags & 4) != 0, ss->masterVolume, (ss->flags & 8) != 0,
            unsigned(p->bufferSize), ss->tempo, true, ss->mixGroups.get());
}

} // namespace med
