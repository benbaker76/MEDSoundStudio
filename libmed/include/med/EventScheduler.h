// EventScheduler (32060 bytes, MED: AudioDevice+184): events the render
// stamps with the output time they become audible, delivered when that time
// is reached. MED delivered them from a 1 ms multimedia timer (timeSetEvent
// -> fptc 0x490380 -> process 0x4900F0) against timeGetTime; the timer also
// polled the DirectSound device (audioTimerTick 0x4322B0) with a QPC overrun
// guard.
//
// libmed has no timer and no device: the scheduler runs on **rendered frame
// time**. Mixer::render (med/Mixer.h) stamps events in output milliseconds
// (Mixer::outputTimeMs(): renderedFrames * 1000 / mixRate at the start of
// the block, plus the offset of the tick inside it, as MED computed from
// +75616 / +75596) and calls process(nowMs) after each block with
// nowMs = output time of the block end minus the output latency the app
// reported (Mixer::setOutputLatencyMs). The app may instead call
// process() itself with a finer audible clock (from its own thread: the
// ring is then read on that thread only; see the notes).
//
// Event kinds, as MED's state word (+28):
//   1 position  a play position snapshot: PlayPosition fields (block, line,
//               playSeq, sectionPos, playSeqPos, subSong) applied to the
//               sub-song (SubSong::position, followFlag cleared) so the UI
//               follows the *audible* position; then MainMsg::RefreshPosition
//               (at most every 40 ms, not while AppState::followFlag)
//   2 MIDI      a short message; port -1 = every open port
//               (MidiOut::sendToAll 0x474BE0, else MidiOut::sendShort 0x474B80)
//   3 SysEx     a queued MidiDump (MidiOut::queueSysex 0x475B60 at queue
//               time, MidiSysexSender::send 0x474F40 when due)
//   4 done      a cancelled position / flushed MIDI event (skipped)
//   5 sync      sets followFlag (+5520) of the last sub-song a position
//               event was applied to (g_lastScheduledSubSong)
// A full ring (the write slot not free) drops the event, as in MED.
#pragma once

#include <array>
#include <cstdint>

namespace med {

class PlayPosition;   // med/Song.h
class SubSong;        // med/Song.h
struct MidiDump;      // med/Song.h

enum class SchedEventType : int32_t {
    Free = 0,
    Position = 1,
    Midi = 2,
    Sysex = 3,
    Done = 4,
    Sync = 5,
};

// 32 bytes in MED: data[6], timeMs (+24), state (+28). The six data words
// held either the position snapshot, {port, msg} or {sysex slot}; here they
// are named fields.
struct SchedEvent {
    int32_t block = 0;           // +0  position | MIDI: port   | SysEx: sender slot id
    int32_t line = 0;            // +4  position | MIDI: message
    int32_t playSeq = 0;         // +8
    int32_t sectionPos = 0;      // +12
    int32_t playSeqPos = 0;      // +16
    SubSong* subSong = nullptr;  // +20
    int32_t timeMs = 0;          // +24 output time it is due
    SchedEventType state = SchedEventType::Free;  // +28

    int32_t port() const { return block; }
    uint32_t msg() const { return uint32_t(line); }
};

// SubSong of the last position event applied (0xDC872C); the sync event
// sets its followFlag.
extern SubSong* g_lastScheduledSubSong;

class EventScheduler {
public:
    static constexpr unsigned RingSize = 1000;

    EventScheduler() = default;
    // 0x4905C0 (stop2) is the body MED's owner ran on destruction: stop().
    ~EventScheduler();

    // 0x48FEA0: frees every slot, zeroes indices and clocks.
    void reset();
    // 0x48FEF0: snapshot of pos (taken under its lock) as a position event.
    // False if the ring is full.
    bool queuePosition(int32_t timeMs, const PlayPosition& pos);
    // 0x48FF90 (fastcall in MED; the extra argument Mixer passed was unused).
    void queueSyncMarker(int32_t timeMs);
    // 0x48FFE0: port -1 = all ports.
    void queueMidiShort(int32_t timeMs, int32_t port, uint32_t msg);
    // 0x490050: hands dump to MidiOut::queueSysex(port, dump) now (prepares
    // the buffer) and queues its slot id; returns the slot id, 0 if MidiOut
    // refused (nothing queued then).
    int queueMidiLong(int32_t timeMs, int32_t port, const MidiDump* dump);
    // 0x4900D0: lastTimeMs = nowMs (MED: timeGetTime()).
    void resetClock(uint32_t nowMs);
    // 0x4900F0 (the timer tick): delivers every event with timeMs <= nowMs in
    // ring order, then the coalesced UI refresh. MED's device poll and QPC
    // overrun guard are gone (no device).
    void process(uint32_t nowMs);
    // 0x4903B0: reset(); running = true (MED: timerPeriod set by
    // timeBeginPeriod, the flag stop() tests); keeps the poll interval.
    // Returns true.
    bool init(int pollIntervalMs);
    // 0x490450: startTimeMs = nowMs, lastUiPostMs = 0 (MED also started
    // the periodic timer of max(periodMs, timer resolution)).
    void start(uint32_t nowMs, unsigned periodMs);
    // 0x490510: sends every pending MIDI short event at once (marks them done).
    void flushMidi();
    // 0x490580: if running: stops, flushMidi().
    void stop();

    bool isRunning() const { return running; }

    // Ported from Mixer::cancelScheduledPositions (0x47F1E0): from the read
    // index to the first free slot, position events -> done.
    void cancelPositions();

    std::array<SchedEvent, RingSize> ring{};   // +0
    uint32_t readIndex = 0;                    // +32000
    uint32_t writeIndex = 0;                   // +32004
    uint32_t startTimeMs = 0;                  // +32008
    uint32_t lastTimeMs = 0;                   // +32012
    uint32_t lastUiPostMs = 0;                 // +32016
    int32_t pollCountdown = 0;                 // +32020 (device poll: unused in libmed)
    int32_t pollIntervalMs = 0;                // +32024 (device poll: unused in libmed)
    int32_t unk32028 = 0;                      // +32028 cleared by reset, never read
    // +32032 timerPeriod: MED's "running" test (nonzero after init until
    // stop); +32036 timerId, +32040 qpcFreq, +32048 maxPollTicks,
    // +32056 hasQpc, +32057 overrunCount: timer / QPC state, dropped.
    bool running = false;
};

} // namespace med
