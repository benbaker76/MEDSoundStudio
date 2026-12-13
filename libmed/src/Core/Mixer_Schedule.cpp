// The Mixer's scheduled events (audio.backend): stamped with the output
// time of the current tick, bufferTimeBaseMs + 1000 * framesMixed /
// mixRate (unsigned 32-bit, as MED). Without a scheduler (offline renders)
// they are dropped, as MED did without a device. The MIDI ones
// (0x47F200..0x47F280) are the midi module's.
#include "med/Mixer.h"

#include "med/EventScheduler.h"
#include "med/Song.h"

namespace med {

namespace {

int32_t tickTimeMs(const Mixer& m)
{
    return int32_t(m.bufferTimeBaseMs + (1000u * m.framesMixed) / m.mixRate);
}

} // namespace

// 0x47F160
void Mixer::schedulePositionUpdate(const PlayPosition& pos)
{
    if (scheduler)
        scheduler->queuePosition(tickTimeMs(*this), pos);
}

// 0x47F1A0 (MED also passed (1000 * framesMixed) % mixRate, unused)
void Mixer::scheduleSyncMarker()
{
    if (scheduler)
        scheduler->queueSyncMarker(tickTimeMs(*this));
}

// 0x47F1E0
void Mixer::cancelScheduledPositions()
{
    if (scheduler)
        scheduler->cancelPositions();
}

} // namespace med
