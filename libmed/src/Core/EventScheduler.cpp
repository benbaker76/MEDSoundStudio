// Events stamped with the output time they become audible (med/EventScheduler.h).
// MED ran process() from a 1 ms multimedia timer against timeGetTime; here
// the caller passes the clock (Mixer::render: rendered output time minus
// the output latency).
#include "med/EventScheduler.h"

#include "med/AppState.h"
#include "med/Host.h"
#include "med/MidiOut.h"
#include "med/Song.h"

namespace med {

// 0xDC872C
SubSong* g_lastScheduledSubSong = nullptr;

namespace {

SchedEvent& slotAt(std::array<SchedEvent, EventScheduler::RingSize>& ring, uint32_t i)
{
    return ring[i];
}

void advanceIndex(uint32_t& i)
{
    if (++i >= EventScheduler::RingSize)
        i = 0;
}

} // namespace

// The body MED ran when the device deleted its scheduler (0x4905C0, an
// identical copy of stop()).
EventScheduler::~EventScheduler()
{
    stop();
}

// 0x48FEA0 (lastUiPostMs is not cleared, as in MED)
void EventScheduler::reset()
{
    for (SchedEvent& e : ring)
        e.state = SchedEventType::Free;
    writeIndex = 0;
    readIndex = 0;
    startTimeMs = 0;
    pollIntervalMs = 0;
    lastTimeMs = 0;
    pollCountdown = 0;
    unk32028 = 0;
}

// 0x48FEF0
bool EventScheduler::queuePosition(int32_t timeMs, const PlayPosition& pos)
{
    SchedEvent& e = slotAt(ring, writeIndex);
    if (e.state != SchedEventType::Free)
        return false;
    e.timeMs = timeMs;
    {
        std::lock_guard<std::recursive_mutex> lock(pos.lock);
        e.block = pos.block;
        e.line = pos.line;
        e.playSeq = pos.playSeq;
        e.sectionPos = pos.sectionPos;
        e.playSeqPos = pos.playSeqPos;
        e.subSong = pos.subSong;
    }
    e.state = SchedEventType::Position;
    advanceIndex(writeIndex);
    return true;
}

// 0x48FF90
void EventScheduler::queueSyncMarker(int32_t timeMs)
{
    SchedEvent& e = slotAt(ring, writeIndex);
    if (e.state != SchedEventType::Free)
        return;
    e.timeMs = timeMs;
    e.state = SchedEventType::Sync;
    advanceIndex(writeIndex);
}

// 0x48FFE0
void EventScheduler::queueMidiShort(int32_t timeMs, int32_t port, uint32_t msg)
{
    SchedEvent& e = slotAt(ring, writeIndex);
    if (e.state != SchedEventType::Free)
        return;
    e.timeMs = timeMs;
    e.block = port;
    e.line = int32_t(msg);
    e.state = SchedEventType::Midi;
    advanceIndex(writeIndex);
}

// 0x490050: MidiOut prepares the dump now; when the ring is full the slot
// stays taken in MidiOut and the id is still returned (MED's behaviour).
int EventScheduler::queueMidiLong(int32_t timeMs, int32_t port, const MidiDump* dump)
{
    MidiOut* out = app().midiOut.get();
    if (!out || !dump)
        return 0;
    int slot = out->queueSysex(port, *dump);
    if (slot) {
        SchedEvent& e = slotAt(ring, writeIndex);
        if (e.state == SchedEventType::Free) {
            e.timeMs = timeMs;
            e.block = slot;
            e.state = SchedEventType::Sysex;
            advanceIndex(writeIndex);
        }
    }
    return slot;
}

// 0x4900D0
void EventScheduler::resetClock(uint32_t nowMs)
{
    lastTimeMs = nowMs;
}

// 0x4900F0
void EventScheduler::process(uint32_t nowMs)
{
    // MED also counted the elapsed time down to the next device poll
    // (audioTimerTick, with a QPC overrun guard); there is no device here.
    lastTimeMs = nowMs;
    const int32_t now = int32_t(nowMs);
    bool positionApplied = false;

    SchedEvent* e = &ring[readIndex];
    while (e->state != SchedEventType::Free && e->timeMs <= now) {
        switch (e->state) {
        case SchedEventType::Position: {
            // The audible position goes to the sub-song, so the UI follows
            // what is heard rather than what was rendered.
            SubSong* ss = e->subSong;
            PlayPosition p;
            p = ss->position;
            PlayPositionData d;
            d.block = e->block;
            d.line = e->line;
            d.playSeq = e->playSeq;
            d.sectionPos = e->sectionPos;
            d.playSeqPos = e->playSeqPos;
            d.subSong = e->subSong;
            p.assignFrom(d);
            g_lastScheduledSubSong = ss;
            ss->followFlag = false;
            ss->setPosition(p);
            positionApplied = true;
            break;
        }
        case SchedEventType::Midi:
            if (MidiOut* out = app().midiOut.get()) {
                if (e->port() == -1)
                    out->sendToAll(e->msg());
                else
                    out->sendShort(e->port(), e->msg());
            }
            break;
        case SchedEventType::Sysex:
            if (MidiOut* out = app().midiOut.get())
                out->sysexSender.send(e->block);
            break;
        case SchedEventType::Sync:
            if (g_lastScheduledSubSong)
                g_lastScheduledSubSong->followFlag = true;
            break;
        default:
            break;
        }
        e->state = SchedEventType::Free;
        advanceIndex(readIndex);
        e = &ring[readIndex];
    }

    // One coalesced refresh: not while the app follows on its own, not while
    // the last one is unhandled, at most every 40 ms.
    AppState& a = app();
    if (positionApplied && !a.followFlag && a.refreshPending.load() == 0
        && nowMs >= lastUiPostMs + 40) {
        ++a.refreshPending;
        host().notify(MainMsg::RefreshPosition, 0, 0);
        lastUiPostMs = nowMs;
    }
}

// 0x4903B0: MED raised the timer resolution (timeBeginPeriod; the period
// is the "running" flag stop() tests) and checked for a usable QPC.
bool EventScheduler::init(int pollInterval)
{
    reset();
    running = true;
    pollIntervalMs = pollInterval;
    return true;
}

// 0x490450: MED also started the periodic timer (fptc 0x490380).
void EventScheduler::start(uint32_t nowMs, unsigned /*periodMs*/)
{
    lastUiPostMs = 0;
    startTimeMs = nowMs;
}

// 0x490510: port -1 events go through sendShort too here (MED's).
void EventScheduler::flushMidi()
{
    uint32_t i = readIndex;
    int count = 0;
    while (ring[i].state != SchedEventType::Free) {
        if (count++ >= int(RingSize))
            break;
        if (ring[i].state == SchedEventType::Midi) {
            if (MidiOut* out = app().midiOut.get())
                out->sendShort(ring[i].port(), ring[i].msg());
            ring[i].state = SchedEventType::Done;
        }
        advanceIndex(i);
    }
}

// 0x490580
void EventScheduler::stop()
{
    if (running) {
        running = false;
        flushMidi();
    }
}

// Mixer::cancelScheduledPositions (0x47F1E0). MED walked until a free slot;
// a completely full ring would never end, so the walk stops after one lap.
void EventScheduler::cancelPositions()
{
    uint32_t i = readIndex;
    for (unsigned n = 0; n < RingSize && ring[i].state != SchedEventType::Free; ++n) {
        if (ring[i].state == SchedEventType::Position)
            ring[i].state = SchedEventType::Done;
        advanceIndex(i);
    }
}

} // namespace med
