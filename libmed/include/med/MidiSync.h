// Following MIDI clock from the input port (the port's own: MED SoundStudio
// only sent clock, MidiOut / Player::sendMidiClock). Config 2713 "MIDI
// settings: Follow Clock In".
//
// What arrives on the input thread (MidiIn::onShortMsg):
//   F8 timing clock   24 a beat; their rate and phase time the ticks
//   FA start          play the song from its start  } on the next clock,
//   FB continue       play on from the current      } as the spec has it
//                     (or song-position) place
//   FC stop           stop
//   F2 song position  sixteenths from the song's start: the edit position
//                     moves there (while stopped, as the spec has it)
// Start / continue / stop / song position go to the main window as
// MainMsg::MidiTransport (wParam a Transport, lParam the sixteenths).
//
// The mixer asks for every tick's length (tickFrames, on the audio thread).
// A beat is 6 * linesPerBeat ticks (MED's BPM tempo: framesPerTick =
// 10 * rate / (tempo * linesPerBeat)), so one clock is linesPerBeat / 4
// ticks. While the clock runs the tick lasts as the clock says; after a
// MIDI start or continue it is also kept in phase: each tick is placed
// where its clock position will be heard (the audio is heard
// outputLatency after it is rendered), nudging any error away over a
// few ticks.
#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>

namespace med {

struct ConfigEntry;

class MidiSync {
public:
    enum class Transport : int { Start = 1, Continue = 2, Stop = 3, SongPosition = 4 };

    // cfg 2713
    void setEnabled(bool on);
    bool enabled() const { return enabled_.load(std::memory_order_relaxed); }

    // ---- input thread ----
    // A system real-time or song-position message (status | data << 8 ..),
    // at `now` seconds (any steady clock: the one nowSeconds reads).
    void onMessage(uint32_t msg, double now);

    // ---- main thread ----
    // Before starting playback for a MIDI start / continue: the next
    // playback is locked to the clock's phase from its first tick.
    void armPhase();

    // ---- audio thread ----
    // A realtime playback starts (Mixer::init): tick count 0.
    void onPlaybackStart();
    // `frame` (frames rendered since the playback started) is being
    // rendered now: the frame-to-time mapping.
    void noteRender(uint64_t frame, uint32_t rate, double now);
    // The length of the tick that starts at `frame`, when the clock is
    // being followed: false (use the song's tempo) when it isn't.
    bool tickFrames(uint64_t frame, uint32_t rate, int linesPerBeat, double latencySec, uint32_t& frames);

    // The tempo the clock gives, 0 when none is arriving.
    double bpm(double now) const;

    static double nowSeconds();

private:
    static constexpr int Window = 24;   // clocks the rate is averaged over

    std::atomic<bool> enabled_{false};

    mutable std::mutex lock_;
    // the clock (input thread writes, audio thread reads)
    double intervals_[Window] = {};
    int numIntervals_ = 0, nextInterval_ = 0;
    double lastClockTime_ = -1;   // < 0: none yet
    double interval_ = 0;         // seconds a clock; 0: unknown
    int64_t clocksSinceStart_ = -1;   // after FA / FB: the first F8 is 0
    double phaseClockTime_ = 0;       // a recent clock's time and number,
    int64_t phaseClock_ = -1;         // for placing the ticks

    // the playback (audio thread; armed by the main thread)
    std::atomic<bool> armed_{false};
    bool locked_ = false;    // this playback follows the phase
    int64_t ticks_ = 0;      // ticks started in this playback
    double tickFrac_ = 0;    // the fraction carried between tick lengths
    bool started_ = false;   // between FA / FB and FC
    Transport pending_{};    // FA / FB: sent with the next clock
    int offRun_ = 0, offDir_ = 0;   // clocks in a row off the average (a tempo step)
    double timeOffset_ = 0;  // smoothed (time - frame / rate)
    bool haveOffset_ = false;
};

MidiSync& midiSync();

// cfg 2713 onChange: midiSync().setEnabled(value != 0).
void cfgMidiFollowClock(ConfigEntry* e);

} // namespace med
